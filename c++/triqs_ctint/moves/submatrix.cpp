// Copyright (c) 2017--present, The Simons Foundation
// This file is part of TRIQS/ctint and is licensed under the terms of GPLv3 or later.
// SPDX-License-Identifier: GPL-3.0-or-later
// See LICENSE in the root of this distribution for details.

#include "./submatrix.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace triqs_ctint::moves {

  namespace {

    // The two (c, c^dagger) pairs of a vertex, as lazy_det_operation puts them in the blocks: pair 0 in block b1 (= b2),
    // pair 1 in block b3 (= b4)
    struct vertex_pairs {
      int block[2];
      c_t c[2];
      cdag_t cdag[2];
    };

    vertex_pairs pairs_of(vertex_t const &v) {
      auto const &x = v.idx;
      if (x.b1 != x.b2 or x.b3 != x.b4 or x.b1 == x.b3)
        TRIQS_RUNTIME_ERROR << "use_submatrix needs density-density vertices with their two pairs in two different blocks (as U n_up n_dn)";
      return {{x.b1, x.b3},
              {c_t{v.tau2, x.u2, v.vertex_label, 0, v.s}, c_t{v.tau4, x.u4, v.vertex_label, 1, v.s}},
              {cdag_t{v.tau1, x.u1, v.vertex_label, 0, v.s}, cdag_t{v.tau3, x.u3, v.vertex_label, 1, v.s}}};
    }

  } // namespace

  mc_weight_t submatrix::attempt() {
    auto &dets      = qmc_config->dets;
    auto &vertices  = qmc_config->vertex_lst;
    int n_fact      = vertex_factories.size();
    long n_blocks   = dets.size();
    using pair_t    = det_t::pair_t;
    TRIQS_ASSERT(not n_vertices.empty());

    // Every step: insertion or removal (1/2 each), the number of vertices n, and for an insertion its n candidate
    // vertices (cand[first], ..., cand[first + n - 1]). With n_vertices = {1} the random numbers are drawn as before
    // the multi-vertex steps existed.
    struct step_t {
      bool insert;
      int n;
      long first;
    };
    std::vector<step_t> steps(n_steps);
    std::vector<vertex_t> cand;
    for (auto &st : steps) {
      st.insert = rng() < 0.5;
      st.n      = (n_vertices.size() == 1) ? n_vertices[0] : n_vertices[rng(int(n_vertices.size()))];
      st.first  = long(cand.size());
      if (st.insert)
        for (int k = 0; k < st.n; ++k) cand.push_back(vertex_factories[rng(n_fact)]());
    }

    // The candidates' pairs, appended to their blocks as off pairs
    std::vector<std::vector<c_t>> xc(n_blocks);
    std::vector<std::vector<cdag_t>> yc(n_blocks);
    std::vector<std::array<pair_t, 2>> cand_pair(cand.size());
    for (long k = 0; k < long(cand.size()); ++k) {
      auto vp = pairs_of(cand[k]);
      for (int a : {0, 1}) {
        int b = vp.block[a];
        cand_pair[k][a] = {long(xc[b].size()), 0}; // candidate index in its block, made a pair after begin_batch
        xc[b].push_back(vp.c[a]);
        yc[b].push_back(vp.cdag[a]);
      }
    }

    // The vertices on: the existing ones (their pairs found when first chosen for removal) and accepted candidates
    struct on_t {
      long k;      // index in vertices (existing) or in cand (candidate)
      bool is_cand;
      bool found;  // pairs known
      std::array<int, 2> block;
      std::array<pair_t, 2> pr;
    };
    std::vector<on_t> on;
    on.reserve(vertices.size() + cand.size());
    for (long k = 0; k < long(vertices.size()); ++k) on.push_back({k, false, false, {0, 0}, {}});

    for (long b = 0; b < n_blocks; ++b) dets[b].begin_batch(std::move(xc[b]), std::move(yc[b]));

    // The pairs a step switches, gathered per block: one try_toggle per block, all its pairs together
    std::vector<std::vector<pair_t>> toggles(n_blocks);
    std::vector<int> touched;
    auto add_pair = [&](int b, pair_t const &p) {
      if (toggles[b].empty()) touched.push_back(b);
      toggles[b].push_back(p);
    };
    auto try_toggles = [&]() {
      g_tau_scalar_t det_ratio = 1;
      for (int b : touched) det_ratio *= dets[b].try_toggle(toggles[b]);
      return det_ratio;
    };
    auto end_toggles = [&](bool accepted) {
      for (int b : touched) {
        if (accepted)
          dets[b].accept_toggle();
        else
          dets[b].reject_toggle();
        toggles[b].clear();
      }
      touched.clear();
    };

    mc_weight_t sign = 1;
    long order       = vertices.size();
    std::vector<char> removed(vertices.size(), 0);
    std::vector<char> accepted(cand.size(), 0);
    std::vector<long> pick;

    for (auto const &st : steps) {
      int n = st.n;
      if (st.insert) {
        // As moves::insert with n_insertions = n: prod_k amplitude_k n_fact / proposition_proba_k / (order + n)^n
        if (max_order != -1 and order + n >= max_order) continue;
        double proposal_ratio = 1.0 / std::pow(double(order + n), n);
        U_scalar_t amplitude  = 1;
        for (int k = 0; k < n; ++k) {
          long c        = st.first + k;
          auto const &v = cand[c];
          proposal_ratio *= n_fact / v.proposition_proba;
          amplitude *= v.amplitude;
          auto vp = pairs_of(v);
          for (int i : {0, 1}) add_pair(vp.block[i], dets[vp.block[i]].candidate(cand_pair[c][i].i));
        }
        auto R = mc_weight_t{try_toggles()} * proposal_ratio * amplitude;
        bool acc = rng() < std::min(1.0, double(std::abs(R)));
        end_toggles(acc);
        if (acc) {
          sign *= R / std::abs(R);
          for (int k = 0; k < n; ++k) {
            long c  = st.first + k;
            auto vp = pairs_of(cand[c]);
            on.push_back({c, true, true, {vp.block[0], vp.block[1]},
                          {dets[vp.block[0]].candidate(cand_pair[c][0].i), dets[vp.block[1]].candidate(cand_pair[c][1].i)}});
            accepted[c] = 1;
          }
          order += n;
        }
      } else {
        // As moves::remove with n_removals = n: n uniformly chosen vertices, rejected unless all distinct;
        // prod_k proposition_proba_k / (n_fact amplitude_k) * order^n
        if (long(on.size()) < n) continue;
        pick.clear();
        bool distinct = true;
        for (int k = 0; k < n and distinct; ++k) {
          long a = rng(int(on.size()));
          if (std::find(pick.begin(), pick.end(), a) != pick.end()) distinct = false;
          pick.push_back(a);
        }
        if (not distinct) continue;
        double proposal_ratio = std::pow(double(order), n);
        U_scalar_t amplitude  = 1;
        for (long a : pick) {
          auto &o       = on[a];
          auto const &v = o.is_cand ? cand[o.k] : vertices[o.k];
          if (not o.found) { // an existing vertex: its pairs in the matrices at the start of the batch
            auto vp = pairs_of(v);
            for (int i : {0, 1}) {
              o.block[i] = vp.block[i];
              o.pr[i]    = dets[o.block[i]].find_pair(vp.c[i], vp.cdag[i]);
            }
            o.found = true;
          }
          proposal_ratio *= v.proposition_proba / n_fact;
          amplitude *= v.amplitude;
          for (int i : {0, 1}) add_pair(o.block[i], o.pr[i]);
        }
        auto R = mc_weight_t{try_toggles()} * proposal_ratio / amplitude;
        bool acc = rng() < std::min(1.0, double(std::abs(R)));
        end_toggles(acc);
        if (acc) {
          sign *= R / std::abs(R);
          std::sort(pick.begin(), pick.end(), std::greater<>()); // swap-and-pop from the back keeps lower indices valid
          for (long a : pick) {
            auto const &o = on[a];
            if (o.is_cand)
              accepted[o.k] = 0;
            else
              removed[o.k] = 1;
            on[a] = on.back();
            on.pop_back();
          }
          order -= n;
        }
      }
    }

    for (auto &d : dets) d.end_batch();

    // The vertex list: drop the removed vertices, append the accepted candidates
    std::vector<vertex_t> new_list;
    new_list.reserve(order);
    for (long k = 0; k < long(vertices.size()); ++k)
      if (not removed[k]) new_list.push_back(vertices[k]);
    for (long k = 0; k < long(cand.size()); ++k)
      if (accepted[k]) new_list.push_back(cand[k]);
    vertices = std::move(new_list);

    return sign;
  }

} // namespace triqs_ctint::moves
