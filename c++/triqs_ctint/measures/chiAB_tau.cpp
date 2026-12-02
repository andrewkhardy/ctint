// Copyright (c) 2018--present, The Simons Foundation
// This file is part of TRIQS/ctint and is licensed under the terms of GPLv3 or later.
// SPDX-License-Identifier: GPL-3.0-or-later
// See LICENSE in the root of this distribution for details.

#include "./chiAB_tau.hpp"
#include "./../types.hpp"

using namespace triqs::utility;

namespace triqs_ctint::measures {

  chiAB_tau::chiAB_tau(params_t const &params_, qmc_config_t &qmc_config_, container_set *results)
     : params(params_), qmc_config(qmc_config_), results(results), tau_mesh{params_.beta, Boson, params_.n_tau_chi2} {

    if (params.chi_A_vec.size() == 0 or params.chi_B_vec.size() == 0)
      TRIQS_RUNTIME_ERROR << " Empty operator vector detected in chiAB measurement \n";

    for (auto A : params.chi_A_vec) A_vec.emplace_back(get_terms(A, params.gf_struct));
    for (auto B : params.chi_B_vec) B_vec.emplace_back(get_terms(B, params.gf_struct));

    // Init measurement container and capture view
    results->chiAB_tau = gf<imtime>{tau_mesh, make_shape(A_vec.size(), B_vec.size())};
    chiAB_tau_.rebind(results->chiAB_tau.value());
    chiAB_tau_() = 0;
  }

  void chiAB_tau::accumulate(mc_weight_t sign) {
    // Accumulate sign
    Z += sign;

    for (auto [j, B] : enumerate(B_vec))
      for (auto &term_B : B)
        for (auto [i, A] : enumerate(A_vec))
          for (auto &term_A : A)
            for (auto tau : tau_mesh) {
              auto tau_point  = make_tau_t(double(tau));
              auto taup_point = tau_point;

              // Time-Ordering
              tau_point.n += 3;  // tau -> tau^{+++}
              taup_point.n += 2; // taup -> tau^{++}

              if (tau.index() == params.n_tau_chi2 - 1) {
                tau_point  = tau_t::get_beta_minus();
                taup_point = tau_t::get_beta_minus_minus();
              }

              chiAB_tau_[tau](i, j) += sign * chiAB_detail::insert_AB(qmc_config, term_A, term_B, tau_point, taup_point);
            }
  }

  void chiAB_tau::collect_results(mpi::communicator const &comm) {
    // The error bar from the jackknife over the ranks, from the sums of this rank (chiAB_detail::rank_jackknife_error)
    auto N_local = nda::array<dcomplex, 3>(chiAB_tau_.data());
    results->chiAB_tau_error = gf<imtime>{tau_mesh, make_shape(A_vec.size(), B_vec.size())};
    results->chiAB_tau_error.value().data() = chiAB_detail::rank_jackknife_error(N_local, dcomplex(Z), comm);

    // Collect results and normalize
    Z          = mpi::all_reduce(Z, comm);
    chiAB_tau_ = mpi::all_reduce(chiAB_tau_, comm);
    chiAB_tau_ = chiAB_tau_ / Z;
  }

} // namespace triqs_ctint::measures
