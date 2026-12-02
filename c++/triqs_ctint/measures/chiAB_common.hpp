// Copyright (c) 2018--present, The Simons Foundation
// This file is part of TRIQS/ctint and is licensed under the terms of GPLv3 or later.
// SPDX-License-Identifier: GPL-3.0-or-later
// See LICENSE in the root of this distribution for details.

#pragma once
#include "../qmc_config.hpp"
#include <cmath>
#include <limits>

namespace triqs_ctint::measures::chiAB_detail {

  /// One term a c^+ c of a bosonic operator: (a, (block of c^+, block of c), (index of c^+, index of c))
  using op_term_t = std::tuple<dcomplex, std::pair<int, int>, std::pair<int, int>>;

  /**
   * The contribution of the current configuration to <A(tau) B(0)> for one term of A and one of B, by insertion: A's
   * c^+ at tau_cdag_A and c at tau_c_A, B's c^+ at 0^+ and c at 0 (without the configuration's sign).
   */
  inline dcomplex insert_AB(qmc_config_t &qmc_config, op_term_t const &A, op_term_t const &B, tau_t tau_cdag_A, tau_t tau_c_A) {
    auto &[coef_A, bl_pair_A, idx_pair_A] = A;
    auto &[coef_B, bl_pair_B, idx_pair_B] = B;
    auto [bl_cdag_A, bl_c_A]              = bl_pair_A;
    auto [bl_cdag_B, bl_c_B]              = bl_pair_B;
    auto cdag_A                           = cdag_t{tau_cdag_A, idx_pair_A.first};
    auto c_A                              = c_t{tau_c_A, idx_pair_A.second};
    auto cdag_B                           = cdag_t{tau_t::get_zero_plus(), idx_pair_B.first};
    auto c_B                              = c_t{tau_t::get_zero(), idx_pair_B.second};

    // Determine the block order in the quartet of operators
    bool is_AABB = (bl_cdag_A == bl_c_A && bl_cdag_B == bl_c_B);
    bool is_ABAB = (bl_cdag_A == bl_c_B && bl_cdag_B == bl_c_A);
    bool is_AAAA = is_AABB && is_ABAB;

    // Define the determinants to operate on
    auto &det_1 = qmc_config.dets[bl_cdag_A];
    auto &det_2 = is_AABB ? qmc_config.dets[bl_cdag_B] : qmc_config.dets[bl_c_A];

    // TODO Extend for measurement of pairing response functions
    dcomplex res = 0;
    if (is_AAAA)
      res = coef_A * coef_B * det_1.try_insert2(0, 1, 0, 1, c_A, c_B, cdag_A, cdag_B);
    else if (is_AABB)
      res = coef_A * coef_B * det_1.try_insert(0, 0, c_A, cdag_A) * det_2.try_insert(0, 0, c_B, cdag_B);
    else if (is_ABAB) // In this case we have to swap c_A and c_B, which leads to a minus sign
      res = -coef_A * coef_B * det_1.try_insert(0, 0, c_B, cdag_A) * det_2.try_insert(0, 0, c_A, cdag_B);
    // Note: All other block combinations vanish

    det_1.reject_last_try();
    det_2.reject_last_try();
    return res;
  }

  /**
   * Error bar of the ratio sum_r N_r / sum_r Z_r over the MPI ranks r (N_r = sum of sign x value, Z_r = sum of signs on
   * rank r), by the jackknife over ranks: the estimates without one rank, (N - N_r) / (Z - Z_r), spread by
   * sqrt((R - 1) / R sum_r (est_r - mean)^2). The ranks are independent Markov chains, so this error includes the
   * autocorrelation of each chain. Real part = error of the real part, imaginary part = error of the imaginary part.
   * NaN on a single rank.
   */
  template <int Rank>
  nda::array<dcomplex, Rank> rank_jackknife_error(nda::array<dcomplex, Rank> const &N_r, dcomplex Z_r, mpi::communicator const &comm) {
    long R = comm.size();
    auto err = nda::array<dcomplex, Rank>(N_r.shape());
    if (R < 2) {
      double nan = std::numeric_limits<double>::quiet_NaN();
      err()      = dcomplex{nan, nan};
      return err;
    }
    // The estimates without one rank, their mean over the ranks, and the sum of their squared deviations
    auto N   = mpi::all_reduce(N_r, comm);
    auto Z   = mpi::all_reduce(Z_r, comm);
    auto est = nda::array<dcomplex, Rank>((N - N_r) / (Z - Z_r));
    auto mean = nda::array<dcomplex, Rank>(mpi::all_reduce(est, comm));
    auto dev  = nda::array<dcomplex, Rank>(N_r.shape());
    long n    = est.size();
    for (long k = 0; k < n; ++k) {
      dcomplex d      = est.data()[k] - mean.data()[k] / double(R);
      dev.data()[k] = dcomplex{d.real() * d.real(), d.imag() * d.imag()};
    }
    dev      = mpi::all_reduce(dev, comm);
    double f = double(R - 1) / double(R);
    for (long k = 0; k < n; ++k) err.data()[k] = dcomplex{std::sqrt(f * dev.data()[k].real()), std::sqrt(f * dev.data()[k].imag())};
    return err;
  }

} // namespace triqs_ctint::measures::chiAB_detail
