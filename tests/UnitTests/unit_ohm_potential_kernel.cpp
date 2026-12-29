/****************************************************************************
 * trust-LiMe — arithmetic-only unit tests for the discrete Ohm law.
 *
 * Pins, on a small Cartesian patch, the Phase-1 electrical core:
 *   - J = sigma(-grad phi + u x B) with a TPFA face-current balance,
 *   - discrete charge conservation (div J = 0 to machine precision),
 *   - electrode BCs (Dirichlet voltage, prescribed injected current) and
 *     insulating walls (natural J.n = 0),
 *   - Joule heating q = |J|^2/sigma with the electrical power closure
 *     (sum of electrode powers = volume Joule dissipation),
 *   - the open-circuit (J = 0, grad phi = u x B) and short-circuit
 *     (phi constant, J = sigma u x B) moving-conductor limits of an EM pump.
 *
 * Every configuration has an exact discrete solution on the uniform patch,
 * so all tolerances are machine-level, not discretization-level.
 *
 * See tests/UnitTests/README.txt for how to build and run.
 ****************************************************************************/

#pragma GCC diagnostic push
#if __GNUC__ < 9
#pragma GCC diagnostic ignored "-Wsuggest-override"
#endif
#include <gtest/gtest.h>
#pragma GCC diagnostic pop

#include <Ohm_potential_kernel.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace
{

using Ohm_potential_kernel::BC_ELECTRODE_DIRICHLET;
using Ohm_potential_kernel::BC_ELECTRODE_FLUX;
using Ohm_potential_kernel::BC_INSULATING;

// nx * ny grid of unit cells; face_normales are the oriented unit areas
// (magnitude = face area = 1), face_dist the TPFA distances (1 between cell
// centres, 0.5 at boundary faces), volumes 1.
struct DuctPatch
{
  int nx;
  int ny;
  int dim = 2;
  int nfe = 4;
  int ne = 0;
  int nf = 0;
  std::vector<double> volumes;
  std::vector<double> face_normales;
  std::vector<double> face_dist;
  std::vector<int> face_voisins;
  std::vector<int> elem_faces;

  explicit DuctPatch(int nxi, int nyi)
    : nx(nxi), ny(nyi), ne(nx * ny)
  {
    volumes.assign(static_cast<std::size_t>(ne), 1.);
    elem_faces.assign(static_cast<std::size_t>(ne) * static_cast<std::size_t>(nfe), -1);
    for (int j = 0; j < ny; j++)
      {
        add_face(-1, cell(0, j), 1., 0., 0.5, -1, 0);        // left wall, cell -x side
        for (int i = 1; i < nx; i++)
          add_face(cell(i - 1, j), cell(i, j), 1., 0., 1., 1, 0);
        add_face(cell(nx - 1, j), -1, 1., 0., 0.5, 1, -1);   // right wall, cell +x side
      }
    for (int i = 0; i < nx; i++)
      {
        add_face(-1, cell(i, 0), 0., 1., 0.5, -1, 2);        // bottom wall, cell -y side
        for (int j = 1; j < ny; j++)
          add_face(cell(i, j - 1), cell(i, j), 0., 1., 1., 3, 2);
        add_face(cell(i, ny - 1), -1, 0., 1., 0.5, 3, -1);   // top wall, cell +y side
      }
    nf = static_cast<int>(face_voisins.size()) / 2;
  }

  int cell(int i, int j) const { return j * nx + i; }

private:
  void add_face(int e0, int e1, double nxn, double nyn, double dist, int slot0, int slot1)
  {
    const int f = static_cast<int>(face_voisins.size() / 2);
    face_voisins.push_back(e0);
    face_voisins.push_back(e1);
    face_normales.push_back(nxn);
    face_normales.push_back(nyn);
    face_dist.push_back(dist);
    if (e0 >= 0 && slot0 >= 0)
      elem_faces[static_cast<std::size_t>(e0) * static_cast<std::size_t>(nfe) + static_cast<std::size_t>(slot0)] = f;
    if (e1 >= 0 && slot1 >= 0)
      elem_faces[static_cast<std::size_t>(e1) * static_cast<std::size_t>(nfe) + static_cast<std::size_t>(slot1)] = f;
  }
};

// Dense column-major-free row-major solve: A (ne*ne), b (ne) -> x.
// Rows of Ohm_potential_kernel::assemble_phi_system may repeat entries.
bool solve_dense(const std::vector<std::vector<std::pair<int, double>>>& rows,
                 const std::vector<double>& rhs, std::vector<double>& x)
{
  const int ne = static_cast<int>(rows.size());
  std::vector<double> a(static_cast<std::size_t>(ne) * static_cast<std::size_t>(ne), 0.);
  for (int r = 0; r < ne; r++)
    for (const auto& [c, v] : rows[static_cast<std::size_t>(r)])
      if (c >= 0 && c < ne)
        a[static_cast<std::size_t>(r) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(c)] += v;
  x = rhs;
  for (int col = 0; col < ne; col++)
    {
      int piv = col;
      for (int r = col + 1; r < ne; r++)
        if (std::fabs(a[static_cast<std::size_t>(r) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(col)])
            > std::fabs(a[static_cast<std::size_t>(piv) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(col)]))
          piv = r;
      if (std::fabs(a[static_cast<std::size_t>(piv) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(col)])
          < 1.e-14)
        return false;
      if (piv != col)
        {
          for (int c = 0; c < ne; c++)
            std::swap(a[static_cast<std::size_t>(col) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(c)],
                      a[static_cast<std::size_t>(piv) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(c)]);
          std::swap(x[static_cast<std::size_t>(col)], x[static_cast<std::size_t>(piv)]);
        }
      const double d = a[static_cast<std::size_t>(col) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(col)];
      for (int c = col; c < ne; c++)
        a[static_cast<std::size_t>(col) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(c)] /= d;
      x[static_cast<std::size_t>(col)] /= d;
      for (int r = 0; r < ne; r++)
        if (r != col)
          {
            const double f = a[static_cast<std::size_t>(r) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(col)];
            for (int c = col; c < ne; c++)
              a[static_cast<std::size_t>(r) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(c)]
                -= f * a[static_cast<std::size_t>(col) * static_cast<std::size_t>(ne) + static_cast<std::size_t>(c)];
            x[static_cast<std::size_t>(r)] -= f * x[static_cast<std::size_t>(col)];
          }
    }
  return true;
}

// Run the full pipeline on a patch and collect the standard diagnostics.
struct OhmSolve
{
  std::vector<double> tau, emf_flux, phi, currents, div, grad, j, q;
  std::vector<double> rhs;
  std::vector<std::vector<std::pair<int, double>>> rows;
  double net = 0.;

  OhmSolve(const DuctPatch& patch, const std::vector<double>& sigma,
           const std::vector<double>& emf_cells,
           const std::vector<int>& bc_type, const std::vector<double>& bc_value)
  {
    Ohm_potential_kernel::face_transmissibilities(patch.ne, patch.dim, patch.nf,
                                                  patch.face_voisins, patch.face_normales,
                                                  sigma, patch.face_dist, tau);
    Ohm_potential_kernel::emf_face_flux(patch.ne, patch.dim, patch.nf,
                                        patch.face_voisins, patch.face_normales,
                                        sigma, emf_cells, emf_flux);
    Ohm_potential_kernel::assemble_phi_system(patch.ne, patch.ne, patch.dim, patch.nfe,
                                              patch.face_voisins, patch.elem_faces,
                                              patch.face_normales, tau, emf_flux,
                                              bc_type, bc_value, rows, rhs);
    phi.assign(static_cast<std::size_t>(patch.ne), 0.);
    if (!solve_dense(rows, rhs, phi))
      {
        ADD_FAILURE() << "singular Ohm potential system";
        return;
      }
    Ohm_potential_kernel::face_currents(patch.nf, patch.face_voisins, patch.face_normales,
                                         phi, tau, bc_type, bc_value, emf_flux, currents);
    Ohm_potential_kernel::divergence_of_face_flux(patch.ne, patch.ne, patch.nfe,
                                                  patch.volumes, patch.face_voisins,
                                                  patch.elem_faces, currents, div);
    Ohm_potential_kernel::gradient_elements(patch.ne, patch.ne, patch.dim, patch.nfe,
                                            patch.volumes, patch.face_voisins, patch.elem_faces,
                                            patch.face_normales, phi, bc_type, bc_value, grad);
    Ohm_potential_kernel::current_density_elements(patch.ne, patch.dim, sigma, grad, emf_cells, j);
    Ohm_potential_kernel::joule_heating_elements(patch.ne, patch.dim, sigma, j, q);
    net = Ohm_potential_kernel::net_boundary_current(patch.nf, patch.face_voisins, currents, bc_type);
  }
};

void expect_conservation(const OhmSolve& s)
{
  double scale = 1.;
  for (const double c : s.currents)
    scale = std::max(scale, std::fabs(c));
  for (const double d : s.div)
    EXPECT_NEAR(d, 0., 1.e-10 * scale) << "discrete charge conservation violated";
}
}

TEST(OhmPotentialKernel, ElectrodePairGivesLinearPotentialAndUniformCurrent)
{
  const DuctPatch patch(4, 3);
  const double sigma = 3.0;
  std::vector<double> sig(static_cast<std::size_t>(patch.ne), sigma);
  std::vector<double> emf(static_cast<std::size_t>(patch.ne) * 2, 0.);
  std::vector<int> bc(static_cast<std::size_t>(patch.nf), BC_INSULATING);
  std::vector<double> bcv(static_cast<std::size_t>(patch.nf), 0.);
  const double l = static_cast<double>(patch.nx);
  const double v0 = 2.0;
  // x-oriented boundary faces: left wall stores (ghost, fluid) with n=+x,
  // right wall stores (fluid, ghost) with n=+x (see DuctPatch::add_face).
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      const int e = e0 >= 0 ? e0 : e1;
      const bool vertical = patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] == 0.;
      if (!vertical || (e0 >= 0 && e1 >= 0))
        continue;
      const int i = e % patch.nx;
      if (i == 0)
        {
          bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_DIRICHLET;
          bcv[static_cast<std::size_t>(f)] = v0;
        }
      else if (i == patch.nx - 1)
        {
          bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_DIRICHLET;
          bcv[static_cast<std::size_t>(f)] = 0.;
        }
    }

  const OhmSolve s(patch, sig, emf, bc, bcv);
  // Exact linear potential phi(x) = v0 * (1 - (x+0.5)/L) at cell centres.
  for (int e = 0; e < patch.ne; e++)
    {
      const double x = static_cast<double>(e % patch.nx) + 0.5;
      EXPECT_NEAR(s.phi[static_cast<std::size_t>(e)], v0 * (1. - x / l), 1.e-11);
    }
  // Uniform conduction current J_x = sigma * v0 / L through every vertical
  // interior face (face current F = J * area, areas are 1).
  const double jx = sigma * v0 / l;
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      if (e0 < 0 || e1 < 0 || patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] != 0.)
        continue;
      EXPECT_NEAR(s.currents[static_cast<std::size_t>(f)], jx, 1.e-10) << "face " << f;
    }
  expect_conservation(s);
  EXPECT_NEAR(s.net, 0., 1.e-10 * jx);
  // Element Ohm current and Joule heating, and the power closure
  // (volume dissipation = electrode power V * I).
  for (int e = 0; e < patch.ne; e++)
    {
      EXPECT_NEAR(s.j[static_cast<std::size_t>(e) * 2], jx, 1.e-9);
      EXPECT_NEAR(s.j[static_cast<std::size_t>(e) * 2 + 1], 0., 1.e-9);
      EXPECT_NEAR(s.q[static_cast<std::size_t>(e)], jx * jx / sigma, 1.e-9);
    }
  double joule = 0.;
  for (const double qq : s.q)
    joule += qq; // cell volumes are 1
  EXPECT_NEAR(joule, v0 * jx * static_cast<double>(patch.ny), 1.e-8);
}

TEST(OhmPotentialKernel, OpenCircuitMovingConductorCarriesNoCurrent)
{
  const DuctPatch patch(5, 2);
  const double sigma = 4.0;
  const double emf = 2.5; // uniform u x B along +x
  std::vector<double> sig(static_cast<std::size_t>(patch.ne), sigma);
  std::vector<double> emf_cells(static_cast<std::size_t>(patch.ne) * 2, 0.);
  for (int e = 0; e < patch.ne; e++)
    emf_cells[static_cast<std::size_t>(e) * 2] = emf;
  std::vector<int> bc(static_cast<std::size_t>(patch.nf), BC_INSULATING);
  std::vector<double> bcv(static_cast<std::size_t>(patch.nf), 0.);
  // Left end: one electrode held at phi = 0 (the return of the external
  // circuit, carrying zero current in open circuit).  Right end: a
  // current-injected electrode set to the open value J.n = 0.
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      const int e = e0 >= 0 ? e0 : e1;
      const bool vertical = patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] == 0.;
      if (!vertical || (e0 >= 0 && e1 >= 0))
        continue;
      const int i = e % patch.nx;
      if (i == 0)
        bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_DIRICHLET; // phi = 0 pin
      else if (i == patch.nx - 1)
        {
          bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_FLUX;
          bcv[static_cast<std::size_t>(f)] = 0.; // open circuit: J.n = 0
        }
    }

  const OhmSolve s(patch, sig, emf_cells, bc, bcv);
  const double l = static_cast<double>(patch.nx);
  // Balance of the imposed EMF: grad phi = u x B, so phi(x) = emf * x and
  // J = sigma(-grad phi + u x B) = 0 (open-circuit pump voltage).
  for (int e = 0; e < patch.ne; e++)
    {
      const int i = e % patch.nx;
      const double x = static_cast<double>(i) + 0.5;
      EXPECT_NEAR(s.phi[static_cast<std::size_t>(e)], emf * x, 1.e-10);
      if (i < patch.nx - 1)
        {
          // Away from the current-injected electrode the Green-Gauss trace of
          // phi is exact for the linear field, so J = sigma(-grad phi + emf) = 0.
          EXPECT_NEAR(s.j[static_cast<std::size_t>(e) * 2], 0., 1.e-9);
          EXPECT_NEAR(s.q[static_cast<std::size_t>(e)], 0., 1.e-9);
        }
      else
        {
          // At a prescribed-flux face the reconstructed face value of phi is
          // the cell value (zero-gradient trace), an O(h) reconstruction error
          // — the POC's wall-current finding, now pinned: J stays bounded by
          // the short-circuit value while the FACE currents remain exact.
          EXPECT_LE(std::fabs(s.j[static_cast<std::size_t>(e) * 2]), sigma * emf + 1.e-9);
        }
    }
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      if (e0 < 0 || e1 < 0 || patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] != 0.)
        continue;
      EXPECT_NEAR(s.currents[static_cast<std::size_t>(f)], 0., 1.e-10);
    }
  expect_conservation(s);
  EXPECT_NEAR(s.net, 0., 1.e-10);
  EXPECT_NEAR(l * emf, emf * l, 0.); // the open-circuit voltage scale: U_oc = |EMF| * L
}

TEST(OhmPotentialKernel, ShortCircuitMovesSigmaEmfCurrentAtFlatPotential)
{
  const DuctPatch patch(5, 2);
  const double sigma = 4.0;
  const double emf = 2.5;
  std::vector<double> sig(static_cast<std::size_t>(patch.ne), sigma);
  std::vector<double> emf_cells(static_cast<std::size_t>(patch.ne) * 2, 0.);
  for (int e = 0; e < patch.ne; e++)
    emf_cells[static_cast<std::size_t>(e) * 2] = emf;
  std::vector<int> bc(static_cast<std::size_t>(patch.nf), BC_INSULATING);
  std::vector<double> bcv(static_cast<std::size_t>(patch.nf), 0.);
  // Left electrode pins phi = 0; the right electrode draws the short-circuit
  // current J.n = sigma*emf (the maximum the EMF can sustain).
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      const int e = e0 >= 0 ? e0 : e1;
      const bool vertical = patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] == 0.;
      if (!vertical || (e0 >= 0 && e1 >= 0))
        continue;
      const int i = e % patch.nx;
      if (i == 0)
        bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_DIRICHLET; // phi = 0
      else if (i == patch.nx - 1)
        {
          bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_FLUX;
          bcv[static_cast<std::size_t>(f)] = sigma * emf;
        }
    }

  const OhmSolve s(patch, sig, emf_cells, bc, bcv);
  // Flat potential, uniform current J = sigma*emf everywhere.
  for (int e = 0; e < patch.ne; e++)
    {
      EXPECT_NEAR(s.phi[static_cast<std::size_t>(e)], 0., 1.e-10);
      EXPECT_NEAR(s.j[static_cast<std::size_t>(e) * 2], sigma * emf, 1.e-8);
      EXPECT_NEAR(s.q[static_cast<std::size_t>(e)], sigma * emf * emf, 1.e-8);
    }
  const double jx = sigma * emf;
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      if (e0 < 0 || e1 < 0 || patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] != 0.)
        continue;
      EXPECT_NEAR(s.currents[static_cast<std::size_t>(f)], jx, 1.e-10);
    }
  expect_conservation(s);
  EXPECT_NEAR(s.net, 0., 1.e-10 * jx);
  // Energy: all the Joule heat here comes from the mechanical force holding
  // the flow against the braking Lorentz force: P_mech = int q dV = sigma
  // emf^2 * L * A; the electrodes exchange no net electric power (one is at
  // phi = 0).  Check the dissipation integral instead.
  double joule = 0.;
  for (const double qq : s.q)
    joule += qq;
  const double l = static_cast<double>(patch.nx);
  const double area = static_cast<double>(patch.ny);
  EXPECT_NEAR(joule, sigma * emf * emf * l * area, 1.e-8);
}

TEST(OhmPotentialKernel, SeriesConductivitiesKeepFluxContinuous)
{
  const DuctPatch patch(6, 2);
  std::vector<double> sig(static_cast<std::size_t>(patch.ne), 0.);
  for (int e = 0; e < patch.ne; e++)
    sig[static_cast<std::size_t>(e)] = (e % patch.nx < patch.nx / 2) ? 1.0 : 8.0;
  std::vector<double> emf(static_cast<std::size_t>(patch.ne) * 2, 0.);
  std::vector<int> bc(static_cast<std::size_t>(patch.nf), BC_INSULATING);
  std::vector<double> bcv(static_cast<std::size_t>(patch.nf), 0.);
  const double v0 = 5.0;
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      const int e = e0 >= 0 ? e0 : e1;
      const bool vertical = patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] == 0.;
      if (!vertical || (e0 >= 0 && e1 >= 0))
        continue;
      const int i = e % patch.nx;
      bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_DIRICHLET;
      bcv[static_cast<std::size_t>(f)] = (i == 0) ? v0 : 0.;
    }

  const OhmSolve s(patch, sig, emf, bc, bcv);
  const double s1 = 1.0, s2 = 8.0;
  const double l1 = 3., l2 = 3.;
  const double jx = v0 / (l1 / s1 + l2 / s2);
  const double drop1 = jx * l1 / s1;
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      if (e0 < 0 || e1 < 0 || patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] != 0.)
        continue;
      EXPECT_NEAR(s.currents[static_cast<std::size_t>(f)], jx, 1.e-10) << "face " << f;
    }
  for (int e = 0; e < patch.ne; e++)
    {
      const int i = e % patch.nx;
      const double x = static_cast<double>(i) + 0.5;
      const double phi_exact = (x < l1) ? v0 - jx * x / s1 : v0 - drop1 - jx * (x - l1) / s2;
      EXPECT_NEAR(s.phi[static_cast<std::size_t>(e)], phi_exact, 1.e-10) << "cell " << e;
      if (i == 2 || i == 3)
        continue; // Green-Gauss reconstruction is O(h) across the sigma jump
      EXPECT_NEAR(s.j[static_cast<std::size_t>(e) * 2], jx, 1.e-8) << "cell " << e;
    }
  expect_conservation(s);
  // Joule closure, exactly discrete: the electrode power V * J * A equals the
  // dissipation summed over ALL faces, F_f * (phi_e0 - phi_e1), where the
  // ghost value at a Dirichlet electrode face is the electrode potential V.
  // (The boundary half-cells carry (phi_e - V) * I, which the elementwise
  // Green-Gauss |J|^2/sigma sum misses at O(h) — the same wall-reconstruction
  // limitation the POC found for the magnetic current.)
  double diss = 0.;
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      double drop;
      if (e0 >= 0 && e1 >= 0)
        drop = s.phi[static_cast<std::size_t>(e0)] - s.phi[static_cast<std::size_t>(e1)];
      else if (bc[static_cast<std::size_t>(f)] == BC_ELECTRODE_DIRICHLET)
        {
          const double v = bcv[static_cast<std::size_t>(f)];
          drop = (e0 >= 0) ? s.phi[static_cast<std::size_t>(e0)] - v : v - s.phi[static_cast<std::size_t>(e1)];
        }
      else
        continue; // insulating (F = 0) and prescribed-flux faces carry the
                  // electrode work through the flux BC, not a phi drop
      diss += s.currents[static_cast<std::size_t>(f)] * drop;
    }
  EXPECT_NEAR(diss, v0 * jx * static_cast<double>(patch.ny), 1.e-8);
}

TEST(OhmPotentialKernel, AnalyticPotentialAnnihilatesTheAssembledBalance)
{
  // Consistency probe: feed the exact open-circuit potential (grad phi = emf)
  // into the assembled rows: rows*phi - rhs must vanish cell by cell, i.e.
  // the discrete balance represents "div J = 0" with J = sigma*(-grad phi +
  // emf) + the insulating walls and the zero-current electrode exactly.
  const DuctPatch patch(4, 4);
  const double sigma = 2.0;
  const double emf = 1.5;
  std::vector<double> sig(static_cast<std::size_t>(patch.ne), sigma);
  std::vector<double> emf_cells(static_cast<std::size_t>(patch.ne) * 2, 0.);
  for (int e = 0; e < patch.ne; e++)
    emf_cells[static_cast<std::size_t>(e) * 2] = emf;
  std::vector<int> bc(static_cast<std::size_t>(patch.nf), BC_INSULATING);
  std::vector<double> bcv(static_cast<std::size_t>(patch.nf), 0.);
  for (int f = 0; f < patch.nf; f++)
    {
      const int e0 = patch.face_voisins[static_cast<std::size_t>(f) * 2];
      const int e1 = patch.face_voisins[static_cast<std::size_t>(f) * 2 + 1];
      const int e = e0 >= 0 ? e0 : e1;
      const bool vertical = patch.face_normales[static_cast<std::size_t>(f) * 2 + 1] == 0.;
      if (!vertical || (e0 >= 0 && e1 >= 0) || e % patch.nx != 0)
        continue;
      bc[static_cast<std::size_t>(f)] = BC_ELECTRODE_DIRICHLET; // phi = 0 pin only
    }
  std::vector<double> tau, emf_flux, rhs;
  std::vector<std::vector<std::pair<int, double>>> rows;
  Ohm_potential_kernel::face_transmissibilities(patch.ne, patch.dim, patch.nf,
                                                patch.face_voisins, patch.face_normales,
                                                sig, patch.face_dist, tau);
  Ohm_potential_kernel::emf_face_flux(patch.ne, patch.dim, patch.nf,
                                      patch.face_voisins, patch.face_normales,
                                      sig, emf_cells, emf_flux);
  Ohm_potential_kernel::assemble_phi_system(patch.ne, patch.ne, patch.dim, patch.nfe,
                                            patch.face_voisins, patch.elem_faces,
                                            patch.face_normales, tau, emf_flux,
                                            bc, bcv, rows, rhs);
  std::vector<double> phi_exact(static_cast<std::size_t>(patch.ne), 0.);
  for (int e = 0; e < patch.ne; e++)
    phi_exact[static_cast<std::size_t>(e)] = emf * (static_cast<double>(e % patch.nx) + 0.5);
  double worst = 0.;
  for (int r = 0; r < patch.ne; r++)
    {
      double acc = -rhs[static_cast<std::size_t>(r)];
      for (const auto& [c, v] : rows[static_cast<std::size_t>(r)])
        acc += v * phi_exact[static_cast<std::size_t>(c)];
      worst = std::max(worst, std::fabs(acc));
    }
  const double scale = sigma * emf;
  EXPECT_LE(worst, 1.e-12 * scale) << "assembled balance does not annihilate the analytic solution";
}

TEST(OhmPotentialKernel, HarmonicMeanBlocksDegenerateSigma)
{
  EXPECT_DOUBLE_EQ(Ohm_potential_kernel::harmonic_mean_sigma(4., 4.), 4.);
  EXPECT_DOUBLE_EQ(Ohm_potential_kernel::harmonic_mean_sigma(2., 8.), 3.2);
  EXPECT_DOUBLE_EQ(Ohm_potential_kernel::harmonic_mean_sigma(0., 5.), 0.);
  EXPECT_DOUBLE_EQ(Ohm_potential_kernel::harmonic_mean_sigma(-1., 5.), 0.);
}
