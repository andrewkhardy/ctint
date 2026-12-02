// Copyright (c) 2018--present, The Simons Foundation
// This file is part of TRIQS/ctint and is licensed under the terms of GPLv3 or later.
// SPDX-License-Identifier: GPL-3.0-or-later
// See LICENSE in the root of this distribution for details.

#pragma once
#include "../qmc_config.hpp"
#include "../container_set.hpp"
#include "./chiAB_common.hpp"

namespace triqs_ctint::measures {

  /**
  * Measure of the equal-time $\langle A B \rangle$ by operator insertion: the $\tau = 0$ point of chiAB_tau (A's
  * operators just after B's), without the other $\tau$ points, so n_tau_chi2 times cheaper. Error bar from the jackknife
  * over the MPI ranks.
  */
  struct chiAB_eq {

    chiAB_eq(params_t const &params_, qmc_config_t &qmc_config_, container_set *results);

    /// Accumulate sign x <A B> of the configuration
    void accumulate(mc_weight_t sign);

    /// Collect results and normalize; chiAB_eq_error from the jackknife over the MPI ranks
    void collect_results(mpi::communicator const &comm);

    private:
    // The Monte-Carlo configuration
    qmc_config_t &qmc_config;

    // The results
    container_set *results;

    // The bosonic operator vectors
    std::vector<std::vector<chiAB_detail::op_term_t>> A_vec;
    std::vector<std::vector<chiAB_detail::op_term_t>> B_vec;

    // Sum of sign x <A B> on this rank, and of the signs
    nda::array<dcomplex, 2> acc;
    mc_weight_t Z = 0.0;
  };

} // namespace triqs_ctint::measures
