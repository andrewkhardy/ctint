// Copyright (c) 2017--present, The Simons Foundation
// This file is part of TRIQS/ctint and is licensed under the terms of GPLv3 or later.
// SPDX-License-Identifier: GPL-3.0-or-later
// See LICENSE in the root of this distribution for details.

#pragma once
#include <triqs/mc_tools.hpp>
#include <triqs/gfs.hpp>
#include <triqs/mesh.hpp>
#include <vector>
#include "./vertex.hpp"
#include "./params.hpp"
#include "./solver_core.hpp"

namespace triqs_ctint {

  /// A vertex factory that can generate random vertices for the CTInt
  using vertex_factory_t = std::function<vertex_t()>;

  /// The vertex indices and amplitudes of the terms of h_int, in the order of h_int (the vertex labels)
  std::pair<std::vector<vertex_idx_t>, std::vector<U_scalar_t>> static_vertex_data(params_t const &params);

  /// The static vertex of term `label` of h_int at tau with auxiliary spin s, as the factory makes it
  vertex_t make_static_vertex(params_t const &params, std::vector<vertex_idx_t> const &indices, std::vector<U_scalar_t> const &amplitudes,
                              int label, tau_t tau, int s);

  /// Function that returns a list vertex factories, one for each interaction type
  std::vector<vertex_factory_t> make_vertex_factories(params_t const &params, triqs::mc_tools::random_generator &rng,
                                                      std::optional<block2_gf_const_view<mesh::dlr_imfreq, matrix_valued>> D0_iw,
                                                      std::optional<gf_const_view<mesh::dlr_imfreq, matrix_valued>> Jperp_iw);

} // namespace triqs_ctint
