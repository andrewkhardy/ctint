// Copyright (c) 2018--present, The Simons Foundation
// This file is part of TRIQS/ctint and is licensed under the terms of GPLv3 or later.
// SPDX-License-Identifier: GPL-3.0-or-later
// See LICENSE in the root of this distribution for details.

#pragma once
#include <triqs/stat/lin_binning.hpp>
#include "quartic_block.hpp"
#include "../qmc_config.hpp"
#include "../container_set.hpp"

namespace triqs_ctint::measures {

  /**
  * Measure of $\chi_{AB}(\tau)$ by operator insertion, with its error bar from linear binning (as static_obs)
  */
  struct chiAB_tau {

    chiAB_tau(params_t const &params_, qmc_config_t &qmc_config_, container_set *results);

    /// Accumulate chiAB_tau by operator insertion
    void accumulate(mc_weight_t sign);

    /// Collect results and normalize; chiAB_tau_errors from the binned per-step contributions
    void collect_results(mpi::communicator const &comm);

    private:
    // Capture the parameters
    params_t const &params;

    // The Monte-Carlo configuration
    qmc_config_t &qmc_config;

    // The results (for chiAB_tau_errors)
    container_set *results_;

    // Container for the accumulation
    gf_view<mesh::dlr_imtime, tensor_valued<1>> chiAB_tau_;

    // This step's sign x chi_AB(tau) on (tau node, pair), its linear binning, and the number of steps
    nda::array<dcomplex, 2> step_;
    triqs::stat::lin_binning<nda::array<dcomplex, 2>> bins_;
    long N_ = 0;

    // Grouped operator pairs
    std::vector<quartic_group_t> groups_;

    // The average sign
    mc_weight_t Z = 0.0;

    // Precomputed tau points from the DLR imtime mesh
    long L_;
    std::vector<tau_t> tau_points_;
  };

} // namespace triqs_ctint::measures
