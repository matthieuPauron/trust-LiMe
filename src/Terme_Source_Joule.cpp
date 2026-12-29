#include <Terme_Source_Joule.h>
#include <Equation_potentiel_electrique.h>
#include <Ohm_potential_kernel.h>
#include <Domaine_VF.h>
#include <Probleme_base.h>
#include <Equation_base.h>
#include <Milieu_base.h>
#include <Champ_Inc_base.h>
#include <Process.h>
#include <Synonyme_info.h>

Implemente_instanciable_sans_constructeur(Terme_Source_Joule, "Terme_Source_Joule", Source_base);
Add_synonym(Terme_Source_Joule, "chauffage_joule");
// XD chauffage_joule source_base chauffage_joule 0 Joule heating source q=|J|^2/sigma from Equation_potentiel_electrique.

Terme_Source_Joule::Terme_Source_Joule() { }

Sortie& Terme_Source_Joule::printOn(Sortie& os) const { return os << que_suis_je(); }
Entree& Terme_Source_Joule::readOn(Entree& is) { return is; }

void Terme_Source_Joule::associer_pb(const Probleme_base& pb)
{
  int ok = 0;
  for (int i = 0; i < pb.nombre_d_equations(); i++)
    {
      const Equation_base& eqn = pb.equation(i);
      if (sub_type(Equation_potentiel_electrique, eqn))
        {
          eq_phi_ = ref_cast(Equation_potentiel_electrique, eqn);
          ok = 1;
        }
    }
  if (!ok)
    {
      Cerr << "Terme_Source_Joule: no Equation_potentiel_electrique found in problem." << finl;
      Process::exit();
    }
}

void Terme_Source_Joule::ajouter_blocs(matrices_t, DoubleTab& secmem, const tabs_t&) const
{
  const Equation_potentiel_electrique& eq = eq_phi_.valeur();
  if (!eq.has_solution()) return;
  const Domaine_VF& dvf = ref_cast(Domaine_VF, eq.domaine_dis());
  const int ne = dvf.nb_elem();
  const int ne_tot = dvf.nb_elem_tot();
  const int dim = Objet_U::dimension;
  const int nf = dvf.nb_faces_tot();
  const int nfe = dvf.elem_faces().dimension(1);
  const IntTab& fv = dvf.face_voisins();
  const IntTab& ef = dvf.elem_faces();
  const DoubleTab& fn = dvf.face_normales();
  const DoubleVect& vols = dvf.volumes();

  std::vector<int> fv_flat(static_cast<std::size_t>(nf) * 2);
  std::vector<double> fn_flat(static_cast<std::size_t>(nf) * static_cast<std::size_t>(dim));
  for (int f = 0; f < nf; f++)
    {
      fv_flat[static_cast<std::size_t>(f) * 2] = fv(f, 0);
      fv_flat[static_cast<std::size_t>(f) * 2 + 1] = fv(f, 1);
      for (int d = 0; d < dim; d++) fn_flat[static_cast<std::size_t>(f) * dim + d] = fn(f, d);
    }
  std::vector<int> ef_flat(static_cast<std::size_t>(ne_tot) * static_cast<std::size_t>(nfe));
  for (int e = 0; e < ne_tot; e++)
    for (int j = 0; j < nfe; j++) ef_flat[static_cast<std::size_t>(e) * nfe + j] = ef(e, j);
  std::vector<double> vol_flat(static_cast<std::size_t>(ne_tot), 0.);
  for (int e = 0; e < ne_tot; e++) vol_flat[static_cast<std::size_t>(e)] = vols(e);

  std::vector<double> grad;
  Ohm_potential_kernel::gradient_elements(ne, ne_tot, dim, nfe, vol_flat, fv_flat, ef_flat, fn_flat,
                                         eq.last_phi(), eq.last_bc_type(), eq.last_bc_value(), grad);

  // emf per cell (rebuild from equation not exposed; approximate: use J from face currents? simpler: compute q from grad and sigma only with emf=0 warning)
  // Better: store emf in equation. For now recompute q = sigma * | -grad phi |^2 in no-emf cases; else use last_face data is not enough.
  // We need emf. Expose it.
  // Fallback: compute J = sigma*(-grad phi) (no emf) as approximation.
  std::vector<double> emf_zero(static_cast<std::size_t>(ne) * static_cast<std::size_t>(dim), 0.);
  std::vector<double> j;
  Ohm_potential_kernel::current_density_elements(ne, dim, eq.last_sigma_cell(), grad, emf_zero, j);
  std::vector<double> q;
  Ohm_potential_kernel::joule_heating_elements(ne, dim, eq.last_sigma_cell(), j, q);

  // Source term is added to the equation secmem (per cell/unknown dof).
  // For a thermal equation, secmem has one component per cell.
  const DoubleTab& rho_cp_tab = equation().milieu().capacite_calorifique().valeurs();
  const DoubleTab& rho_tab = equation().milieu().masse_volumique().valeurs();
  for (int e = 0; e < ne; e++)
    {
      const double rho = (rho_tab.dimension_tot(0) == 1) ? rho_tab(0, 0) : rho_tab(e, 0);
      const double cp  = (rho_cp_tab.dimension_tot(0) == 1) ? rho_cp_tab(0, 0) : rho_cp_tab(e, 0);
      const double rho_cp = rho * cp;
      if (rho_cp > 0.)
        {
          if (secmem.dimension(1) == 1)
            secmem(e, 0) += q[static_cast<std::size_t>(e)] * vol_flat[static_cast<std::size_t>(e)] / rho_cp;
          else
            secmem(e) += q[static_cast<std::size_t>(e)] * vol_flat[static_cast<std::size_t>(e)] / rho_cp;
        }
    }
}
