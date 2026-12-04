"""
Generic solver interface for CT-INT.

Provides a functional API to the triqs_ctint solver accepting
Delta_iw and h_loc0 (hybridization + one-body Hamiltonian) as input,
consistent with the cthyb and ctseg generic interfaces.
"""

import numpy as np
import triqs.utility.mpi as mpi

from triqs.gfs import iOmega_n, make_gf_dlr
from triqs.gfs.tools import inverse
from triqs.operators import Operator
from triqs.operators.util.extractors import block_matrix_from_op
from triqs.solver_utils import SolverResults, dlr_inputs, orbitals, charges, density_interaction, polarization

from triqs_ctint import Solver


# Constructor parameter names for Solver (keyword-only)
_CONSTR_PARAM_NAMES = {
    'beta', 'gf_struct', 'dlr_wmax', 'dlr_eps', 'n_tau',
    'use_D', 'use_Jperp', 'n_tau_dynamical_interactions',
    'gtau_is_complex', 'interaction_is_complex',
}


def _build_G0_iw(Delta_iw, h_loc0):
    """Compute G0_iw = (iw - h_loc0 - Delta_iw)^{-1} block by block, on the mesh of Delta_iw."""
    G0_iw = Delta_iw.copy()
    for ibl, (bl, gf) in enumerate(G0_iw):
        gf << inverse(iOmega_n - h_loc0[ibl] - Delta_iw[bl])
    return G0_iw


def solve_generic(
    Delta_iw,
    h_loc0,
    h_int,
    D0_iw=None,
    *,
    dlr=True,
    **solver_params,
):
    """Solve the impurity problem using CT-INT.

    Parameters
    ----------
    Delta_iw : BlockGf
        Hybridization function on MeshDLRImFreq, or on MeshImFreq, which triqs.solver_utils.dlr_inputs takes to a DLR
        of dlr_wmax and dlr_eps (dlr_wmax unset: the smallest that reproduces it), raising when none does. G0 is built
        on that DLR mesh, from which CT-HYB and CT-SEG sample Delta(tau): every solver sees the same Delta.
    h_loc0 : Operator | list of np.ndarray
        One-body Hamiltonian, as a many-body operator or per-block matrices.
    h_int : Operator
        Interaction Hamiltonian.
    D0_iw : Block2Gf, optional
        Bosonic Weiss field of the retarded density-density interaction in CT-SEG's and CT-HYB's convention,
        S = 1/2 sum_ab int int D0_ab(tau - tau') n_a(tau) n_b(tau'), on MeshDLRImFreq or MeshImFreq (to DLR as
        Delta_iw). It is evaluated at the Solver's bosonic DLR nodes and halved there (use_D: one vertex -D0_ab per
        ordered pair), and the orbital charges' correlator is measured (chiAB_tau, unless chi_ops is given) for Pi_iw.
    dlr : bool, optional
        As CT-HYB's and CT-SEG's: every result on the DLR nodes, which is the only mode CT-INT has (False raises).
    **solver_params
        Parameters forwarded to Solver constructor and solve().
        Constructor params: beta, gf_struct, dlr_wmax, dlr_eps, n_tau, use_D, use_Jperp,
                           gtau_is_complex, interaction_is_complex.
        Solve params: n_cycles, alpha, alpha_mode, delta, and all other SolverCore solve params.

    Returns
    -------
    SolverResults
        G_iw, Sigma_iw, Sigma_dynamic, Sigma_HartreeFock on Delta's DLR nodes, density_matrix if measured, and with D0_iw
        Pi_iw of the orbital charges (triqs.solver_utils.polarization) on the Solver's bosonic DLR nodes.
    """
    if not dlr:
        raise ValueError("CT-INT works on the DLR nodes only: dlr=False does not apply")
    mesh = Delta_iw.mesh
    params = solver_params.copy()

    # Extract gf_struct from Delta_iw if not provided
    if 'gf_struct' not in params:
        params['gf_struct'] = [(bl, gf.target_shape[0]) for (bl, gf) in Delta_iw]
    gf_struct = params['gf_struct']

    # Extract beta
    beta = params.pop('beta', mesh.beta)

    Delta_iw, D0_iw = dlr_inputs(Delta_iw, D0_iw, params.get('dlr_wmax'), params.get('dlr_eps', 1e-10))
    params['dlr_wmax'], params['dlr_eps'] = Delta_iw.mesh.w_max, Delta_iw.mesh.eps
    measure_pi = D0_iw is not None and 'chi_ops' not in params
    if D0_iw is not None:
        params['use_D'] = True
    if measure_pi:
        N = charges(gf_struct)
        params.update(measure_chiAB_tau=True, chi_ops=[(A, B) for A in N for B in N])
    if isinstance(h_loc0, Operator):
        h_loc0 = block_matrix_from_op(h_loc0, gf_struct)
    G0_iw = _build_G0_iw(Delta_iw, [np.asarray(m) for m in h_loc0])

    # Split into constructor and solve parameters
    constr_params = {'beta': beta, 'gf_struct': gf_struct}
    solve_kw = {}
    for key, val in params.items():
        if key in _CONSTR_PARAM_NAMES:
            constr_params[key] = val
        else:
            solve_kw[key] = val

    # Create solver and set G0_iw
    S = Solver(**constr_params)
    S.G0_iw << G0_iw
    if D0_iw is not None:
        D0 = S.D0_iw.copy()  # D0 at the Solver's bosonic DLR nodes
        for (b1, b2), d in D0:
            coef = make_gf_dlr(D0_iw[b1, b2])
            for w in d.mesh:
                d[w] = coef(w)
            S.D0_iw[b1, b2] << 0.5 * d

    # Solve
    mpi.report("Solving the impurity problem with CT-INT")
    solve_kw['h_int'] = h_int
    S.solve(**solve_kw)

    # Build results
    # Full Sigma = Sigma_dyn + Sigma_hartree on the DLR nodes: node values only, its constant has no DLR and a DLR fit
    # of it rings (+-0.15 at n >= 9, benchmarks 11-28). Fit Sigma_dynamic (decaying) and add Sigma_HartreeFock instead.
    Sigma_iw = S.Sigma_dyn_iw.copy()
    if S.Sigma_hartree is not None:
        for ibl, (bl, gf) in enumerate(Sigma_iw):
            gf += S.Sigma_hartree[ibl]

    result_kwargs = dict(
        G_iw=S.G_iw,
        Sigma_iw=Sigma_iw,
        Sigma_dynamic=S.Sigma_dyn_iw,
        Solver=S,
    )

    if S.Sigma_hartree is not None:
        result_kwargs['Sigma_HartreeFock'] = list(S.Sigma_hartree)

    if S.density_matrix is not None:
        result_kwargs['density_matrix'] = S.density_matrix
    if measure_pi:
        result_kwargs['Pi_iw'] = _polarization(S, h_int, D0, gf_struct)

    return SolverResults(**result_kwargs)


def _polarization(S, h_int, D0, gf_struct):
    """Pi_iw of the orbital charges at the Solver's bosonic DLR nodes, from their correlator chi_ab = <N_a(tau) N_b>
    - beta <N_a><N_b> delta_nu0 (chiAB_iw of the pairs (N_a, N_b), real, symmetric), as CT-HYB's and CT-SEG's."""
    U = density_interaction(h_int, D0, gf_struct)
    if not np.allclose([complex(w) for w in S.chiAB_iw.mesh], [complex(w) for w in U.mesh]):
        raise RuntimeError("chiAB_iw and D0_iw are not on the same bosonic DLR nodes")
    block = {bl: i for i, (bl, _) in enumerate(gf_struct)}
    N = np.array([S.densities[block[up[0]]][up[1]] + S.densities[block[dn[0]]][dn[1]] for up, dn in orbitals(gf_struct)]).real
    n = len(N)
    chi = U.copy()
    for k, w in enumerate(U.mesh):
        c = S.chiAB_iw.data[k].reshape(n, n).real
        if w.index == 0:
            c = c - U.mesh.beta * np.outer(N, N)
        chi.data[k] = 0.5 * (c + c.T)
    return polarization(chi, U)
