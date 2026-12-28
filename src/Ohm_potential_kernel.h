#ifndef Ohm_potential_kernel_included
#define Ohm_potential_kernel_included

/****************************************************************************
 * trust-LiMe — discrete Ohm law, charge conservation and Joule heating.
 *
 * Pure functions on flat connectivity tables (no mesh, no TRUST object), the
 * same pattern as Correction_Divergence_kernel.h: this defines the Phase-1
 * EM-pump electrical core — the potential equation obtained from
 *
 *     J = sigma * (-grad(phi) + u x B),      div(J) = 0,
 *
 * the electrode / insulating-wall boundary conditions, and the Joule heating
 * density q = |J|^2 / sigma.  The discretisation is a two-point flux (TPFA)
 * control-volume balance of the FACE CURRENTS
 *
 *     F_f = tau_f * (phi_e0 - phi_e1) + emf_f,
 *     tau_f = sigma_f * |N_f| / d_f,      emf_f = sigma_f * (u x B)_f . N_f,
 *
 * with N_f the oriented vector area (face_normales, e0 -> e1, exactly the
 * convention of Correction_Divergence_kernel), sigma_f the harmonic mean of
 * the two adjacent cell conductivities (DCA — flux-continuous at a coefficient
 * jump), d_f the cell-centre (or cell-centre-to-face) distance, and the cell
 * equation sum_f sgn_ef * F_f = 0.  Because the unknown enters only through
 * face currents, charge conservation holds DISCRETELY: after an exact solve,
 * divergence_of_face_flux is zero to the solver tolerance on every cell, and
 * to machine precision when the analytical phi is fed in (pinned by the
 * unit tests).  See docs/content/dev_corner/kernel_reuse.md and the Phase-1
 * report reports/p2-1-empump-phase1-20261228.md.
 *
 * Boundary conditions live in a per-face table (only meaningful when
 * e0 < 0 xor e1 < 0), mirroring the BCTrace table of the Gauss-law kernel:
 *   BC_INSULATING            (0): J . n = 0 — natural, no matrix/RHS entry
 *                                 (the EMF is exactly cancelled at the wall);
 *   BC_ELECTRODE_DIRICHLET   (1): phi = bc_value(f) — voltage-driven electrode,
 *                                 face distance d_f = cell centre to face;
 *   BC_ELECTRODE_FLUX        (2): J . n = bc_value(f) — current-injected
 *                                 electrode (A/m^2, outward from the fluid);
 *                                 Kirchhoff: the signed sum over the domain
 *                                 boundary must vanish in steady state
 *                                 (checked with net_boundary_current).
 * The floating (equipotential, prescribed-total-current) electrode is the
 * two-solve superposition of modes 1 and 2 and is planned for the framework
 * slice; see the Phase-1 report, section "next slice".
 *
 * All tables are flattened exactly as in Correction_Divergence_kernel:
 * face_voisins_flat size nf*2, face_normales_flat size nf*dim,
 * elem_faces_flat size ne*nfe, per-cell fields size ne_tot*components.
 ****************************************************************************/

#include <vector>
#include <cmath>
#include <cstddef>

namespace Ohm_potential_kernel
{

// Boundary-face electrical condition (see the file header for the physics).
enum FaceBC { BC_INSULATING = 0, BC_ELECTRODE_DIRICHLET = 1, BC_ELECTRODE_FLUX = 2 };

/*! @brief Harmonic mean of two conductivities (DCA average: flux-continuous
 *  at a coefficient jump).  Returns 0 when either side is non-positive. */
inline double harmonic_mean_sigma(double s0, double s1)
{
  if (s0 <= 0. || s1 <= 0.)
    return 0.;
  return 2. * s0 * s1 / (s0 + s1);
}

/*! @brief Per-face TPFA electrical conductance tau_f = sigma_f |N_f| / d_f.
 *
 *  @param[in] ne_tot        number of elements (owned + ghost)
 *  @param[in] dim           space dimension (2 or 3)
 *  @param[in] nf            number of faces in the tables
 *  @param[in] face_voisins  flat e0/e1 adjacency, size nf*2 (-1 = boundary)
 *  @param[in] face_normales flat oriented vector areas, size nf*dim
 *  @param[in] sigma         cell conductivity, size ne_tot
 *  @param[in] face_dist     face TPFA distance, size nf: interior faces use
 *                           the e0-e1 centre distance along N, boundary faces
 *                           the distance from the adjacent cell centre to the
 *                           face.  Faces with non-positive distance get
 *                           tau = 0 (no current carried).
 *  @param[out] tau          face conductance, size nf
 */
inline void face_transmissibilities(int ne_tot, int dim, int nf,
                                    const std::vector<int>& face_voisins,
                                    const std::vector<double>& face_normales,
                                    const std::vector<double>& sigma,
                                    const std::vector<double>& face_dist,
                                    std::vector<double>& tau)
{
  tau.assign(static_cast<std::size_t>(nf), 0.);
  if (face_voisins.size() < static_cast<std::size_t>(nf) * 2
      || face_normales.size() < static_cast<std::size_t>(nf) * static_cast<std::size_t>(dim)
      || sigma.size() < static_cast<std::size_t>(ne_tot)
      || face_dist.size() < static_cast<std::size_t>(nf))
    return;
  for (int f = 0; f < nf; f++)
    {
      const int e0 = face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      double area = 0.;
      for (int d = 0; d < dim; d++)
        area += face_normales[static_cast<std::size_t>(f) * static_cast<std::size_t>(dim) + d]
                * face_normales[static_cast<std::size_t>(f) * static_cast<std::size_t>(dim) + d];
      area = std::sqrt(area);
      const double dist = face_dist[static_cast<std::size_t>(f)];
      if (area <= 0. || dist <= 0.)
        continue;
      double sf;
      if (e0 >= 0 && e1 >= 0)
        sf = harmonic_mean_sigma(sigma[static_cast<std::size_t>(e0)], sigma[static_cast<std::size_t>(e1)]);
      else if (e0 >= 0)
        sf = sigma[static_cast<std::size_t>(e0)];
      else if (e1 >= 0)
        sf = sigma[static_cast<std::size_t>(e1)];
      else
        continue; // no neighbour at all (inter-process face): carries no current here
      tau[static_cast<std::size_t>(f)] = sf * area / dist;
    }
}

/*! @brief EMF (induction pump) face flux emf_f = sigma_f (u x B)_f . N_f.
 *
 *  u and B are cell-centred vectors (size ne_tot*dim); the face value is the
 *  arithmetic average of the two adjacent cells (boundary faces: the adjacent
 *  cell), consistent with the tau_f sigma.  A 2D mesh sees the out-of-plane
 *  component of u x B through the in-plane normal only when the caller
 *  supplies it inside `emf` — i.e. emf = u x B is evaluated by the caller as
 *  needed (the POC-style spanwise current is then a given in-plane emf field).
 *
 *  @param[out] emf_flux  face EMF flux, size nf, oriented along N_f (e0 -> e1)
 */
inline void emf_face_flux(int ne_tot, int dim, int nf,
                          const std::vector<int>& face_voisins,
                          const std::vector<double>& face_normales,
                          const std::vector<double>& sigma,
                          const std::vector<double>& emf,
                          std::vector<double>& emf_flux)
{
  emf_flux.assign(static_cast<std::size_t>(nf), 0.);
  if (face_voisins.size() < static_cast<std::size_t>(nf) * 2
      || face_normales.size() < static_cast<std::size_t>(nf) * static_cast<std::size_t>(dim)
      || sigma.size() < static_cast<std::size_t>(ne_tot)
      || emf.size() < static_cast<std::size_t>(ne_tot) * static_cast<std::size_t>(dim))
    return;
  std::vector<double> ef(static_cast<std::size_t>(dim), 0.);
  for (int f = 0; f < nf; f++)
    {
      const int e0 = face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      if (e0 < 0 && e1 < 0)
        continue;
      const std::size_t base = static_cast<std::size_t>(f) * static_cast<std::size_t>(dim);
      if (e0 >= 0 && e1 >= 0)
        {
          const double s0 = sigma[static_cast<std::size_t>(e0)];
          const double s1 = sigma[static_cast<std::size_t>(e1)];
          for (int d = 0; d < dim; d++)
            {
              const std::size_t i0 = static_cast<std::size_t>(e0) * static_cast<std::size_t>(dim)
                                     + static_cast<std::size_t>(d);
              const std::size_t i1 = static_cast<std::size_t>(e1) * static_cast<std::size_t>(dim)
                                     + static_cast<std::size_t>(d);
              ef[static_cast<std::size_t>(d)] = 0.5 * (s0 * emf[i0] + s1 * emf[i1]);
            }
        }
      else
        {
          const int e = e0 >= 0 ? e0 : e1;
          const double s = sigma[static_cast<std::size_t>(e)];
          for (int d = 0; d < dim; d++)
            ef[static_cast<std::size_t>(d)]
              = s * emf[static_cast<std::size_t>(e) * static_cast<std::size_t>(dim)
                        + static_cast<std::size_t>(d)];
        }
      double flux = 0.;
      for (int d = 0; d < dim; d++)
        flux += ef[static_cast<std::size_t>(d)] * face_normales[base + static_cast<std::size_t>(d)];
      emf_flux[static_cast<std::size_t>(f)] = flux;
    }
}

/*! @brief Assemble the discrete charge-conservation system for phi.
 *
 *  Cell equation (owned rows 0..ne-1 over the ne_tot unknowns):
 *      sum_f sgn_ef * [ tau_f (phi_e0 - phi_e1) + emf_f ] = 0,
 *  with the boundary-face modes of FaceBC.  Rows are returned in the
 *  DivergenceRows format of Correction_Divergence_kernel (sparse pairs
 *  (column, coefficient)); rhs collects the imposed electrode values and the
 *  EMF fluxes.  When every boundary face is insulating or prescribed-flux and
 *  the total injected current is compatible, the matrix has the constant
 *  nullspace — pin one electrode (Dirichlet) or solve projected; the caller
 *  decides.
 *
 *  @param[in] tau       face conductance (face_transmissibilities)
 *  @param[in] emf_flux  face EMF flux (emf_face_flux)
 *  @param[in] bc_type   per-face BC mode, size nf (empty = all insulating)
 *  @param[in] bc_value  per-face electrode value, size nf (phi [V] for mode 1,
 *                       J.n [A/m2, outward from the fluid] for mode 2)
 *  @param[out] rows     sparse system rows, size ne
 *  @param[out] rhs      right-hand side, size ne
 */
inline void assemble_phi_system(int ne, int ne_tot, int dim, int nfe,
                                const std::vector<int>& face_voisins,
                                const std::vector<int>& elem_faces,
                                const std::vector<double>& face_normales,
                                const std::vector<double>& tau,
                                const std::vector<double>& emf_flux,
                                const std::vector<int>& bc_type,
                                const std::vector<double>& bc_value,
                                std::vector<std::vector<std::pair<int, double>>>& rows,
                                std::vector<double>& rhs)
{
  (void)ne_tot;
  rows.assign(static_cast<std::size_t>(ne), {});
  rhs.assign(static_cast<std::size_t>(ne), 0.);
  const int nf = static_cast<int>(face_voisins.size() / 2);
  for (int e = 0; e < ne; e++)
    {
      for (int j = 0; j < nfe; j++)
        {
          const int f = elem_faces[static_cast<std::size_t>(e) * static_cast<std::size_t>(nfe)
                                   + static_cast<std::size_t>(j)];
          if (f < 0 || f >= nf)
            continue;
          const int e0 = face_voisins[static_cast<std::size_t>(f) * 2];
          const int e1 = face_voisins[static_cast<std::size_t>(f) * 2 + 1];
          const bool is_e0 = (e0 == e);
          const int other = is_e0 ? e1 : e0;
          const double sgn = is_e0 ? 1. : -1.;
          const double tf = tau[static_cast<std::size_t>(f)];
          const double emf = emf_flux[static_cast<std::size_t>(f)];
          if (other >= 0)
            {
              // Outward current from e = tau*(phi_e - phi_other) + sgn*emf.
              rows[static_cast<std::size_t>(e)]
                .emplace_back(e, tf);
              rows[static_cast<std::size_t>(e)]
                .emplace_back(other, -tf); // ghost columns kept for the interface
              rhs[static_cast<std::size_t>(e)] -= sgn * emf;
              continue;
            }
          // Boundary face: only the existing neighbour contributes.
          const int mode
            = (!bc_type.empty() && f < static_cast<int>(bc_type.size()))
                ? bc_type[static_cast<std::size_t>(f)]
                : BC_INSULATING;
          if (mode == BC_INSULATING)
            continue; // J.n = 0: no matrix, no EMF escape — natural BC
          const double val
            = (!bc_value.empty() && f < static_cast<int>(bc_value.size()))
                ? bc_value[static_cast<std::size_t>(f)]
                : 0.;
          if (mode == BC_ELECTRODE_DIRICHLET)
            {
              // Outward current = tau*(phi_e - V) + sgn*emf, V the electrode potential.
              rows[static_cast<std::size_t>(e)]
                .emplace_back(e, tf);
              rhs[static_cast<std::size_t>(e)] += tf * val - sgn * emf;
            }
          else // BC_ELECTRODE_FLUX: J.n = val, A/m2, outward from the fluid.
            {
              double area = 0.;
              for (int d = 0; d < dim; d++)
                area += face_normales[static_cast<std::size_t>(f) * static_cast<std::size_t>(dim) + d]
                        * face_normales[static_cast<std::size_t>(f) * static_cast<std::size_t>(dim) + d];
              rhs[static_cast<std::size_t>(e)] -= val * std::sqrt(area);
            }
        }
    }
}

/*! @brief Reconstruct the oriented face current F_f (e0 -> e1) from phi.
 *
 *  Same convention as face_normales: F_f > 0 means current flows from e0 to
 *  e1; the outward current from a cell is sgn_ef * F_f (see
 *  divergence_of_face_flux).  Insulating faces carry no net current once the
 *  solve has converged, so they return 0.  For Dirichlet electrodes the ghost
 *  value is the imposed potential V; for flux electrodes the outward current
 *  is the prescribed val * |N|.
 */
inline void face_currents(int nf,
                          const std::vector<int>& face_voisins,
                          const std::vector<double>& face_normales,
                          const std::vector<double>& phi,
                          const std::vector<double>& tau,
                          const std::vector<int>& bc_type,
                          const std::vector<double>& bc_value,
                          const std::vector<double>& emf_flux,
                          std::vector<double>& current_flux)
{
  current_flux.assign(static_cast<std::size_t>(nf), 0.);
  const int dim = (nf > 0) ? static_cast<int>(face_normales.size()) / nf : 0;
  for (int f = 0; f < nf; f++)
    {
      const int e0 = face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      const double tf = tau[static_cast<std::size_t>(f)];
      const double emf = emf_flux[static_cast<std::size_t>(f)];
      if (e0 >= 0 && e1 >= 0)
        {
          current_flux[static_cast<std::size_t>(f)]
            = tf * (phi[static_cast<std::size_t>(e0)] - phi[static_cast<std::size_t>(e1)]) + emf;
          continue;
        }
      const int e = e0 >= 0 ? e0 : e1;
      if (e < 0)
        continue;
      const double sgn = e0 >= 0 ? 1. : -1.; // +1 when the fluid cell is e0 (N points out)
      const int mode
        = (!bc_type.empty() && f < static_cast<int>(bc_type.size()))
            ? bc_type[static_cast<std::size_t>(f)]
            : BC_INSULATING;
      if (mode == BC_INSULATING)
        current_flux[static_cast<std::size_t>(f)] = 0.;
      else if (mode == BC_ELECTRODE_DIRICHLET)
        {
          const double v = (!bc_value.empty() && f < static_cast<int>(bc_value.size()))
                             ? bc_value[static_cast<std::size_t>(f)]
                             : 0.;
          // Conduction current along +N with ghost value V, plus the face EMF.
          current_flux[static_cast<std::size_t>(f)]
            = sgn * tf * (phi[static_cast<std::size_t>(e)] - v) + emf;
        }
      else // BC_ELECTRODE_FLUX: outward current val*|N| is prescribed.
        {
          const double v = (!bc_value.empty() && f < static_cast<int>(bc_value.size()))
                             ? bc_value[static_cast<std::size_t>(f)]
                             : 0.;
          double area = 0.;
          for (int d = 0; d < dim; d++)
            {
              const double n = face_normales[static_cast<std::size_t>(f) * static_cast<std::size_t>(dim) + d];
              area += n * n;
            }
          area = std::sqrt(area);
          const double outward = v * area; // sgn * F_f must equal this
          current_flux[static_cast<std::size_t>(f)] = sgn * outward;
        }
    }
}

/*! @brief Cell divergence of a face-flux field: (1/V_e) sum sgn F_f.
 *
 *  With phi from an exact solve of assemble_phi_system this is zero to the
 *  solver tolerance (discrete charge conservation).
 */
inline void divergence_of_face_flux(int ne, int ne_tot, int nfe,
                                    const std::vector<double>& volumes,
                                    const std::vector<int>& face_voisins,
                                    const std::vector<int>& elem_faces,
                                    const std::vector<double>& flux,
                                    std::vector<double>& div)
{
  (void)ne_tot;
  div.assign(static_cast<std::size_t>(ne), 0.);
  for (int e = 0; e < ne; e++)
    {
      double sum = 0.;
      for (int j = 0; j < nfe; j++)
        {
          const int f = elem_faces[static_cast<std::size_t>(e) * static_cast<std::size_t>(nfe)
                                   + static_cast<std::size_t>(j)];
          if (f < 0)
            continue;
          const bool is_e0 = (face_voisins[static_cast<std::size_t>(f) * 2] == e);
          const double sgn = is_e0 ? 1. : -1.;
          sum += sgn * flux[static_cast<std::size_t>(f)];
        }
      div[static_cast<std::size_t>(e)] = sum / volumes[static_cast<std::size_t>(e)];
    }
}

/*! @brief Total current leaving the fluid through prescribed-flux faces.
 *  Steady charge conservation forces the sum over the whole boundary
 *  (Dirichlet electrodes included) to vanish; a nonzero value flags an
 *  incompatible external circuit.  The face orientation follows
 *  sgn_ef = +1 when the adjacent cell is e0 (flux leaves the fluid along N).
 */
inline double net_boundary_current(int nf,
                                   const std::vector<int>& face_voisins,
                                   const std::vector<double>& current_flux,
                                   const std::vector<int>& bc_type)
{
  double net = 0.;
  for (int f = 0; f < nf; f++)
    {
      const int e0 = face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      if ((e0 < 0) == (e1 < 0))
        continue; // not a physical boundary face
      const int mode
        = (!bc_type.empty() && f < static_cast<int>(bc_type.size()))
            ? bc_type[static_cast<std::size_t>(f)]
            : BC_INSULATING;
      if (mode == BC_INSULATING)
        continue;
      const double sgn = e0 >= 0 ? 1. : -1.;
      net += sgn * current_flux[static_cast<std::size_t>(f)];
    }
  return net;
}

/*! @brief Green-Gauss element gradient of phi.
 *
 *  grad(e) = (1/V_e) sum_f sgn phi_f N_f, face value phi_f = arithmetic
 *  average at interior faces, bc_value at Dirichlet electrodes and phi(e)
 *  elsewhere at walls — the same boundary trace choice as
 *  Correction_Divergence_kernel::divergence_pass1, exact for linear phi on
 *  orthogonal meshes.
 */
inline void gradient_elements(int ne, int ne_tot, int dim, int nfe,
                              const std::vector<double>& volumes,
                              const std::vector<int>& face_voisins,
                              const std::vector<int>& elem_faces,
                              const std::vector<double>& face_normales,
                              const std::vector<double>& phi,
                              const std::vector<int>& bc_type,
                              const std::vector<double>& bc_value,
                              std::vector<double>& grad)
{
  (void)ne_tot;
  grad.assign(static_cast<std::size_t>(ne) * static_cast<std::size_t>(dim), 0.);
  const int nf = static_cast<int>(face_voisins.size() / 2);
  for (int e = 0; e < ne; e++)
    {
      const double inv_ve = 1. / volumes[static_cast<std::size_t>(e)];
      for (int j = 0; j < nfe; j++)
        {
          const int f = elem_faces[static_cast<std::size_t>(e) * static_cast<std::size_t>(nfe)
                                   + static_cast<std::size_t>(j)];
          if (f < 0 || f >= nf)
            continue;
          const int e0 = face_voisins[static_cast<std::size_t>(f) * 2];
          const int e1 = face_voisins[static_cast<std::size_t>(f) * 2 + 1];
          const bool is_e0 = (e0 == e);
          const int other = is_e0 ? e1 : e0;
          const double sgn = is_e0 ? 1. : -1.;
          double trace;
          if (other >= 0)
            trace = 0.5 * (phi[static_cast<std::size_t>(e)] + phi[static_cast<std::size_t>(other)]);
          else
            {
              const int mode
                = (!bc_type.empty() && f < static_cast<int>(bc_type.size()))
                    ? bc_type[static_cast<std::size_t>(f)]
                    : BC_INSULATING;
              if (mode == BC_ELECTRODE_DIRICHLET
                  && !bc_value.empty() && f < static_cast<int>(bc_value.size()))
                trace = bc_value[static_cast<std::size_t>(f)];
              else
                trace = phi[static_cast<std::size_t>(e)];
            }
          for (int d = 0; d < dim; d++)
            grad[static_cast<std::size_t>(e) * static_cast<std::size_t>(dim) + static_cast<std::size_t>(d)]
              += sgn * trace
                 * face_normales[static_cast<std::size_t>(f) * static_cast<std::size_t>(dim) + static_cast<std::size_t>(d)]
                 * inv_ve;
        }
    }
}

/*! @brief Element Ohm current J = sigma (-grad(phi) + emf), emf = u x B. */
inline void current_density_elements(int ne, int dim,
                                     const std::vector<double>& sigma,
                                     const std::vector<double>& grad_phi,
                                     const std::vector<double>& emf,
                                     std::vector<double>& j)
{
  j.assign(static_cast<std::size_t>(ne) * static_cast<std::size_t>(dim), 0.);
  for (int e = 0; e < ne; e++)
    for (int d = 0; d < dim; d++)
      {
        const std::size_t i = static_cast<std::size_t>(e) * static_cast<std::size_t>(dim)
                              + static_cast<std::size_t>(d);
        j[i] = sigma[static_cast<std::size_t>(e)] * (-grad_phi[i] + emf[i]);
      }
}

/*! @brief Element Joule heating density q = |J|^2 / sigma (W/m^3).
 *  Non-positive sigma gives q = 0 (insulating material, no current). */
inline void joule_heating_elements(int ne, int dim,
                                   const std::vector<double>& sigma,
                                   const std::vector<double>& j,
                                   std::vector<double>& q)
{
  q.assign(static_cast<std::size_t>(ne), 0.);
  for (int e = 0; e < ne; e++)
    {
      const double s = sigma[static_cast<std::size_t>(e)];
      if (s <= 0.)
        continue;
      double norm2 = 0.;
      for (int d = 0; d < dim; d++)
        {
          const double jd = j[static_cast<std::size_t>(e) * static_cast<std::size_t>(dim)
                              + static_cast<std::size_t>(d)];
          norm2 += jd * jd;
        }
      q[static_cast<std::size_t>(e)] = norm2 / s;
    }
}

/*! @brief Cross product of two cell-centred dim-vectors (u x B).
 *  3D: full vector; 2D: the in-plane result is zero for in-plane operands,
 *  so the caller supplies the out-of-plane component itself when modelling
 *  spanwise currents (see emf_face_flux). */
inline void cross_product_cells(int ne, int dim,
                                const std::vector<double>& a,
                                const std::vector<double>& b,
                                std::vector<double>& out)
{
  out.assign(static_cast<std::size_t>(ne) * static_cast<std::size_t>(dim), 0.);
  if (dim != 3)
    return;
  for (int e = 0; e < ne; e++)
    {
      const std::size_t b0 = static_cast<std::size_t>(e) * 3;
      out[b0] = a[b0 + 1] * b[b0 + 2] - a[b0 + 2] * b[b0 + 1];
      out[b0 + 1] = a[b0 + 2] * b[b0] - a[b0] * b[b0 + 2];
      out[b0 + 2] = a[b0] * b[b0 + 1] - a[b0 + 1] * b[b0];
    }
}

} // namespace Ohm_potential_kernel

#endif
