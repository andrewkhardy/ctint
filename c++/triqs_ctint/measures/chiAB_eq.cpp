// Copyright (c) 2018--present, The Simons Foundation
// This file is part of TRIQS/ctint and is licensed under the terms of GPLv3 or later.
// SPDX-License-Identifier: GPL-3.0-or-later
// See LICENSE in the root of this distribution for details.

#include "./chiAB_eq.hpp"
#include "./../types.hpp"

using namespace triqs::utility;

namespace triqs_ctint::measures {

  chiAB_eq::chiAB_eq(params_t const &params, qmc_config_t &qmc_config_, container_set *results) : qmc_config(qmc_config_), results(results) {

    if (params.chi_A_vec.size() == 0 or params.chi_B_vec.size() == 0)
      TRIQS_RUNTIME_ERROR << " Empty operator vector detected in chiAB_eq measurement \n";

    for (auto A : params.chi_A_vec) A_vec.emplace_back(get_terms(A, params.gf_struct));
    for (auto B : params.chi_B_vec) B_vec.emplace_back(get_terms(B, params.gf_struct));

    acc = nda::zeros<dcomplex>(A_vec.size(), B_vec.size());
  }

  void chiAB_eq::accumulate(mc_weight_t sign) {
    Z += sign;

    // A at 0^{+++} (c^+) and 0^{++} (c), after B at 0^+ (c^+) and 0 (c): the tau = 0 point of chiAB_tau
    auto tau_cdag_A = make_tau_t(0.0), tau_c_A = make_tau_t(0.0);
    tau_cdag_A.n += 3;
    tau_c_A.n += 2;

    for (auto [j, B] : enumerate(B_vec))
      for (auto &term_B : B)
        for (auto [i, A] : enumerate(A_vec))
          for (auto &term_A : A) acc(i, j) += sign * chiAB_detail::insert_AB(qmc_config, term_A, term_B, tau_cdag_A, tau_c_A);
  }

  void chiAB_eq::collect_results(mpi::communicator const &comm) {
    results->chiAB_eq_error = chiAB_detail::rank_jackknife_error(acc, dcomplex(Z), comm);
    auto Z_total            = mpi::all_reduce(Z, comm);
    results->chiAB_eq       = nda::array<dcomplex, 2>(mpi::all_reduce(acc, comm) / Z_total);
  }

} // namespace triqs_ctint::measures
