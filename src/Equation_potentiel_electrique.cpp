/****************************************************************************
 * trust-LiMe — Equation_potentiel_electrique (steady Ohm-law potential).
 ****************************************************************************/

#include <Equation_potentiel_electrique.h>
#include <Ohm_potential_kernel.h>

#include <Discret_Thyd.h>
#include <Domaine_VF.h>
#include <Domaine_Cl_dis_base.h>
#include <Cond_lim_base.h>
#include <Dirichlet.h>
#include <Neumann.h>
#include <Front_VF.h>
#include <Navier_Stokes_std.h>
#include <Probleme_base.h>
#include <Milieu_base.h>
#include <Param.h>
#include <Motcle.h>
#include <Nom.h>
#include <Champ_Uniforme.h>
#include <Champ_Don_base.h>
#include <Champ_Inc_base.h>
#include <Champ_Fonc_base.h>
#include <Champ_Fonc_Elem_PolyMAC.h>
#include <MD_Vector_tools.h>
#include <Matrix_tools.h>
#include <Array_tools.h>
#include <communications.h>
#include <Process.h>
#include <Domaine_dis_base.h>
#include <Schema_Temps_base.h>

#include <algorithm>
#include <cmath>
#include <vector>

Implemente_instanciable(Equation_potentiel_electrique, "Equation_potentiel_electrique", Equation_base);
// XD Equation_potentiel_electrique Equation_base Equation_potentiel_electrique -1
// XD attr conductivite_electrique field_base conductivite_electrique 1 Electrical conductivity sigma (S/m).
// XD attr solveur_potentiel solveur_sys_base solveur_potentiel 1 Linear solver for the potential system.
// XD attr vitesse_hydraulique rien vitesse_hydraulique 1 Bind the transporting velocity to the Navier-Stokes velocity unknown.
// XD attr vitesse_imposee field_base vitesse_imposee 1 Imposed transporting velocity field.
// XD attr champ_induit field_base champ_induit 1 Imposed magnetic induction field B.
// XD attr champ_induit_impose listf champ_induit_impose 1 Constant imposed magnetic induction vector Bx By Bz.

Sortie& Equation_potentiel_electrique::printOn(Sortie& os) const { return Equation_base::printOn(os); }
Entree& Equation_potentiel_electrique::readOn(Entree& is) { return Equation_base::readOn(is); }

void Equation_potentiel_electrique::set_param(Param& param) const
{
  Equation_base::set_param(param);
  param.ajouter("conductivite_electrique", &sigma_);
  param.ajouter("solveur_potentiel", &solveur_sys_);
  param.ajouter_flag("vitesse_hydraulique", &vitesse_hydraulique_);
  param.ajouter("vitesse_imposee", &vitesse_imposee_);
  param.ajouter("champ_induit", &champ_B_);
  param.ajouter_non_std("champ_induit_impose", (this));
}

int Equation_potentiel_electrique::lire_motcle_non_standard(const Motcle& mot, Entree& is)
{
  if (mot == "vitesse_hydraulique") { vitesse_hydraulique_ = true; return 1; }
  if (mot == "champ_induit_impose")
    {
      for (int d = 0; d < 3; d++) is >> B_impose_[d];
      B_impose_set_ = true;
      return 1;
    }
  return Equation_base::lire_motcle_non_standard(mot, is);
}

void Equation_potentiel_electrique::associer_milieu_base(const Milieu_base& mil) { le_milieu_ = ref_cast(Milieu_base, mil); }
const Milieu_base& Equation_potentiel_electrique::milieu() const { return le_milieu_.valeur(); }
Milieu_base& Equation_potentiel_electrique::milieu() { return le_milieu_.valeur(); }

int Equation_potentiel_electrique::nombre_d_operateurs() const { return 0; }
const Operateur& Equation_potentiel_electrique::operateur(int) const { Process::exit("Equation_potentiel_electrique: no operators."); return *reinterpret_cast<const Operateur*>(this); }
Operateur& Equation_potentiel_electrique::operateur(int) { Process::exit("Equation_potentiel_electrique: no operators."); return *reinterpret_cast<Operateur*>(this); }

const Champ_Inc_base& Equation_potentiel_electrique::inconnue() const { return le_potentiel_.valeur(); }
Champ_Inc_base& Equation_potentiel_electrique::inconnue() { return le_potentiel_.valeur(); }

const Motcle& Equation_potentiel_electrique::domaine_application() const { static Motcle dom("Electrique"); return dom; }

const Champ_Don_base& Equation_potentiel_electrique::champ_sigma() const
{
  if (!sigma_) Process::exit("Equation_potentiel_electrique: conductivite_electrique is required.");
  return sigma_.valeur();
}

bool Equation_potentiel_electrique::get_B_impose(double B[3]) const
{
  if (B_impose_set_)
    {
      B[0] = B_impose_[0];
      B[1] = B_impose_[1];
      B[2] = B_impose_[2];
      return true;
    }
  if (champ_B_)
    {
      const DoubleTab& bv = champ_B_->valeurs();
      const int dim = Objet_U::dimension;
      for (int d = 0; d < 3; d++) B[d] = 0.;
      for (int d = 0; d < dim && d < bv.dimension(1); d++) B[d] = bv(0, d);
      return true;
    }
  return false;
}

void Equation_potentiel_electrique::discretiser()
{
  const Discret_Thyd& dis = ref_cast(Discret_Thyd, discretisation());
  Cerr << "Equation_potentiel_electrique::discretiser()" << finl;
  dis.concentration(schema_temps(), domaine_dis(), le_potentiel_, 1, "potentiel_electrique");
  le_potentiel_->associer_eqn(*this);
  champs_compris_.ajoute_champ(le_potentiel_);
  Equation_base::discretiser();
}

const Navier_Stokes_std* Equation_potentiel_electrique::eq_navier_stokes() const
{
  if (eq_ns_) return &eq_ns_.valeur();
  if (!mon_probleme) return nullptr;
  const Probleme_base& pb = mon_probleme.valeur();
  for (int i = 0; i < pb.nombre_d_equations(); i++)
    {
      const Equation_base& eqn = pb.equation(i);
      if (sub_type(Navier_Stokes_std, eqn)) { eq_ns_ = ref_cast(Navier_Stokes_std, eqn); return &eq_ns_.valeur(); }
    }
  return nullptr;
}

void Equation_potentiel_electrique::completer()
{
  Equation_base::completer();
  if (sigma_) champs_compris_.ajoute_champ(sigma_.valeur());
  if (vitesse_imposee_) champs_compris_.ajoute_champ(vitesse_imposee_.valeur());
  if (champ_B_) champs_compris_.ajoute_champ(champ_B_.valeur());
  // Create post-treatment fields eagerly so post-processing can find them.
  creer_champ(Motcle("courant_ohmique"));
  creer_champ(Motcle("puissance_joule"));
}

DoubleTab& Equation_potentiel_electrique::derivee_en_temps_inco(DoubleTab& derivee)
{
  derivee = 0.;
  return derivee;
}

int Equation_potentiel_electrique::preparer_calcul()
{
  resoudre_potentiel();
  return 1;
}

void Equation_potentiel_electrique::mettre_a_jour(double temps)
{
  resoudre_potentiel();
  inconnue().mettre_a_jour(temps);
}

void Equation_potentiel_electrique::fill_sigma_cells(std::vector<double>& sig) const
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne_tot = dvf.nb_elem_tot();
  sig.assign(static_cast<std::size_t>(ne_tot), 1.);
  if (sigma_)
    {
      const DoubleTab& vals = sigma_->valeurs();
      if (vals.dimension_tot(0) == 1)
        {
          const double s = vals(0, 0);
          for (int e = 0; e < ne_tot; e++) sig[static_cast<std::size_t>(e)] = s;
        }
      else
        {
          const int n = std::min(ne_tot, vals.dimension_tot(0));
          for (int e = 0; e < n; e++) sig[static_cast<std::size_t>(e)] = vals(e, 0);
        }
    }
}

void Equation_potentiel_electrique::fill_emf_cells(std::vector<double>& emf) const
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne_tot = dvf.nb_elem_tot();
  const int dim = Objet_U::dimension;
  emf.assign(static_cast<std::size_t>(ne_tot) * static_cast<std::size_t>(dim), 0.);

  // Velocity field (cell values)
  std::vector<double> u(static_cast<std::size_t>(ne_tot) * static_cast<std::size_t>(dim), 0.);
  bool has_u = false;
  if (vitesse_hydraulique_)
    {
      const Navier_Stokes_std* ns = eq_navier_stokes();
      if (ns)
        {
          // Use element values if available through vitesse_aux_elements-like path? fallback to unknown valeurs
          const DoubleTab& uv = ns->inconnue().valeurs();
          // NS unknown is face-based on VEF/PolyMAC; but we need element velocity.
          // If it's an element field, copy; otherwise leave zero and rely on vitesse_imposee.
          if (uv.dimension_tot(0) == ne_tot && uv.nb_dim() == 2 && uv.dimension(1) == dim)
            {
              for (int e = 0; e < ne_tot; e++)
                for (int d = 0; d < dim; d++) u[static_cast<std::size_t>(e) * dim + d] = uv(e, d);
              has_u = true;
            }
        }
    }
  if (!has_u && vitesse_imposee_)
    {
      const DoubleTab& uv = vitesse_imposee_->valeurs();
      if (uv.dimension_tot(0) == 1)
        for (int e = 0; e < ne_tot; e++)
          for (int d = 0; d < dim; d++) u[static_cast<std::size_t>(e) * dim + d] = uv(0, d);
      else
        for (int e = 0; e < std::min(ne_tot, uv.dimension_tot(0)); e++)
          for (int d = 0; d < dim; d++) u[static_cast<std::size_t>(e) * dim + d] = uv(e, d);
      has_u = true;
    }
  (void)has_u;

  // Magnetic field B
  std::vector<double> B(static_cast<std::size_t>(dim), 0.);
  bool has_B = false;
  if (B_impose_set_)
    {
      for (int d = 0; d < dim; d++) B[static_cast<std::size_t>(d)] = B_impose_[d];
      has_B = true;
    }
  else if (champ_B_)
    {
      const DoubleTab& bv = champ_B_->valeurs();
      // uniform only for now
      for (int d = 0; d < dim; d++) B[static_cast<std::size_t>(d)] = bv(0, d);
      has_B = true;
    }
  if (!has_B) return;

  // emf = u x B
  if (dim == 3)
    {
      for (int e = 0; e < ne_tot; e++)
        {
          const std::size_t b = static_cast<std::size_t>(e) * 3;
          const double ux = u[b], uy = u[b + 1], uz = u[b + 2];
          const double Bx = B[0], By = B[1], Bz = B[2];
          emf[b]     = uy * Bz - uz * By;
          emf[b + 1] = uz * Bx - ux * Bz;
          emf[b + 2] = ux * By - uy * Bx;
        }
    }
  else if (dim == 2)
    {
      // 2D in-plane: u=(ux,uy), B=(Bx,By) -> out-of-plane emf_z = ux*By-uy*Bx.
      // The kernel expects emf as a dim-vector dotted with in-plane normal.
      // For a 2D conduction pump where the induced current is in-plane driven
      // by (u x B) projected, the useful case is B out-of-plane represented
      // as B=[0,0,Bz] given via 3rd component; but dimension==2 means only 2
      // components stored. Handle common case: B_impose_ provided as 3 comps
      // with Bz used when dim==2.
      const double Bz = B_impose_set_ ? B_impose_[2] : 0.;
      for (int e = 0; e < ne_tot; e++)
        {
          const std::size_t b = static_cast<std::size_t>(e) * 2;
          const double ux = u[b], uy = u[b + 1];
          // u x (0,0,Bz) = (uy*Bz, -ux*Bz, 0) -> in-plane emf vector
          emf[b]     =  uy * Bz;
          emf[b + 1] = -ux * Bz;
        }
    }
}

#include <Electrode.h>
#include <Electrode_flux.h>
#include <Paroi_isolante_electrique.h>
#include <Periodique.h>

void Equation_potentiel_electrique::build_bc_tables()
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int nf_tot = dvf.nb_faces_tot();
  bc_type_.assign(static_cast<std::size_t>(nf_tot), (int)Ohm_potential_kernel::BC_INSULATING);
  bc_value_.assign(static_cast<std::size_t>(nf_tot), 0.);

  const Domaine_Cl_dis_base& dom_cl = domaine_Cl_dis();
  for (int icl = 0; icl < dom_cl.nb_cond_lim(); icl++)
    {
      const Cond_lim_base& cl = dom_cl.les_conditions_limites(icl).valeur();
      const Front_VF& fvf = ref_cast(Front_VF, cl.frontiere_dis());
      const int nb_faces_bord = fvf.nb_faces_tot();
      if (sub_type(Electrode, cl))
        {
          const Dirichlet& dir = ref_cast(Dirichlet, cl);
          // Use champ_front values (uniform or per-face)
          const DoubleTab& vals = dir.tab_val_imp(schema_temps().temps_courant());
          for (int k = 0; k < nb_faces_bord; k++)
            {
              const int f = fvf.num_face(k);
              if (f < 0 || f >= nf_tot) continue;
              bc_type_[static_cast<std::size_t>(f)] = (int)Ohm_potential_kernel::BC_ELECTRODE_DIRICHLET;
              const double v = (vals.dimension_tot(0) == 1) ? vals(0, 0)
                               : (k < vals.dimension_tot(0) ? vals(k, 0) : 0.);
              bc_value_[static_cast<std::size_t>(f)] = v;
            }
        }
      else if (sub_type(Electrode_flux, cl))
        {
          const Dirichlet& dir = ref_cast(Dirichlet, cl);
          const DoubleTab& vals = dir.tab_val_imp(schema_temps().temps_courant());
          for (int k = 0; k < nb_faces_bord; k++)
            {
              const int f = fvf.num_face(k);
              if (f < 0 || f >= nf_tot) continue;
              bc_type_[static_cast<std::size_t>(f)] = (int)Ohm_potential_kernel::BC_ELECTRODE_FLUX;
              const double v = (vals.dimension_tot(0) == 1) ? vals(0, 0)
                               : (k < vals.dimension_tot(0) ? vals(k, 0) : 0.);
              bc_value_[static_cast<std::size_t>(f)] = v;
            }
        }
      else if (sub_type(Periodique, cl))
        {
          // Periodic faces are paired by the mesh; leave as default (not insulating).
        }
      else
        {
          // insulating / default
          for (int k = 0; k < nb_faces_bord; k++)
            {
              const int f = fvf.num_face(k);
              if (f < 0 || f >= nf_tot) continue;
              bc_type_[static_cast<std::size_t>(f)] = (int)Ohm_potential_kernel::BC_INSULATING;
            }
        }
    }
}

static std::vector<double> build_face_dist(const Domaine_VF& dvf)
{
  const int nf = dvf.nb_faces_tot();
  const int dim = Objet_U::dimension;
  const IntTab& fv = dvf.face_voisins();
  const DoubleTab& fn = dvf.face_normales();
  const DoubleTab& xp = dvf.xp();
  const DoubleTab& xv = dvf.xv();
  std::vector<double> dist(static_cast<std::size_t>(nf), 0.);
  for (int f = 0; f < nf; f++)
    {
      const int e0 = fv(f, 0);
      const int e1 = fv(f, 1);
      double nrm = 0.;
      for (int d = 0; d < dim; d++) nrm += fn(f, d) * fn(f, d);
      nrm = std::sqrt(nrm);
      if (nrm <= 0.) continue;
      if (e0 >= 0 && e1 >= 0)
        {
          double dn = 0.;
          for (int d = 0; d < dim; d++) dn += (xp(e1, d) - xp(e0, d)) * fn(f, d);
          dist[static_cast<std::size_t>(f)] = std::abs(dn) / nrm;
        }
      else
        {
          const int e = (e0 >= 0) ? e0 : e1;
          double dn = 0.;
          for (int d = 0; d < dim; d++) dn += (xv(f, d) - xp(e, d)) * fn(f, d);
          dist[static_cast<std::size_t>(f)] = std::abs(dn) / nrm;
        }
      if (dist[static_cast<std::size_t>(f)] <= 0.) dist[static_cast<std::size_t>(f)] = nrm; // fallback
    }
  return dist;
}

void Equation_potentiel_electrique::resoudre_potentiel()
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne = dvf.nb_elem();
  const int ne_tot = dvf.nb_elem_tot();
  const int dim = Objet_U::dimension;
  const int nf = dvf.nb_faces_tot();
  const int nfe = dvf.elem_faces().dimension(1);
  const IntTab& face_voisins = dvf.face_voisins();
  const IntTab& elem_faces = dvf.elem_faces();
  const DoubleTab& face_normales = dvf.face_normales();

  std::vector<int> fv_flat(static_cast<std::size_t>(nf) * 2);
  std::vector<double> fn_flat(static_cast<std::size_t>(nf) * static_cast<std::size_t>(dim));
  for (int f = 0; f < nf; f++)
    {
      fv_flat[static_cast<std::size_t>(f) * 2] = face_voisins(f, 0);
      fv_flat[static_cast<std::size_t>(f) * 2 + 1] = face_voisins(f, 1);
      for (int d = 0; d < dim; d++) fn_flat[static_cast<std::size_t>(f) * dim + d] = face_normales(f, d);
    }
  std::vector<int> ef_flat(static_cast<std::size_t>(ne_tot) * static_cast<std::size_t>(nfe));
  for (int e = 0; e < ne_tot; e++)
    for (int j = 0; j < nfe; j++) ef_flat[static_cast<std::size_t>(e) * nfe + j] = elem_faces(e, j);

  fill_sigma_cells(sigma_cell_);
  fill_emf_cells(last_emf_cell_);
  build_bc_tables();

  const std::vector<double> face_dist = build_face_dist(dvf);
  std::vector<double> tau;
  Ohm_potential_kernel::face_transmissibilities(ne_tot, dim, nf, fv_flat, fn_flat, sigma_cell_, face_dist, tau);
  tau_face_ = tau;

  std::vector<double> emf_flux;
  Ohm_potential_kernel::emf_face_flux(ne_tot, dim, nf, fv_flat, fn_flat, sigma_cell_, last_emf_cell_, emf_flux);
  emf_flux_ = emf_flux;

  std::vector<std::vector<std::pair<int, double>>> rows;
  std::vector<double> rhs;
  Ohm_potential_kernel::assemble_phi_system(ne, ne_tot, dim, nfe, fv_flat, ef_flat, fn_flat,
                                            tau, emf_flux, bc_type_, bc_value_, rows, rhs);

  // If all-Neumann (no Dirichlet electrode), pin first cell to remove nullspace.
  bool has_dirichlet = false;
  for (int f = 0; f < nf; f++)
    if (bc_type_[static_cast<std::size_t>(f)] == (int)Ohm_potential_kernel::BC_ELECTRODE_DIRICHLET) { has_dirichlet = true; break; }
  if (!has_dirichlet && ne > 0)
    {
      rows[0].clear();
      rows[0].emplace_back(0, 1.0);
      rhs[0] = 0.0;
      Cerr << "Equation_potentiel_electrique: no Dirichlet electrode, pinning cell 0 (gauge)." << finl;
    }

  // Build sparse matrix
  Stencil stencil(0, 2);
  for (int e = 0; e < ne; e++)
    {
      stencil.append_line(e, e);
      for (const auto& kv : rows[static_cast<std::size_t>(e)])
        if (kv.second != 0.) stencil.append_line(e, kv.first);
    }
  tableau_trier_retirer_doublons(stencil);
  Matrix_tools::allocate_morse_matrix(ne, ne_tot, stencil, matrice_);
  matrice_.sort_stencil();
  for (int e = 0; e < ne; e++)
    for (const auto& kv : rows[static_cast<std::size_t>(e)])
      if (kv.second != 0.) matrice_(e, kv.first) += kv.second;

  DoubleVect secmem;
  MD_Vector_tools::creer_tableau_distribue(le_potentiel_->valeurs().get_md_vector(), secmem);
  for (int e = 0; e < ne; e++) secmem(e) = rhs[static_cast<std::size_t>(e)];

  DoubleVect phi;
  MD_Vector_tools::creer_tableau_distribue(le_potentiel_->valeurs().get_md_vector(), phi);
  phi = 0.;
  solveur_sys_.resoudre_systeme(matrice_, secmem, phi);
  phi.echange_espace_virtuel();

  DoubleTab& vals = le_potentiel_->valeurs();
  for (int e = 0; e < ne; e++) vals(e, 0) = phi(e);
  vals.echange_espace_virtuel();
  le_potentiel_->futur() = le_potentiel_->valeurs();

  phi_cell_.assign(static_cast<std::size_t>(ne_tot), 0.);
  for (int e = 0; e < ne_tot && e < vals.dimension_tot(0); e++) phi_cell_[static_cast<std::size_t>(e)] = vals(e, 0);

  Ohm_potential_kernel::face_currents(nf, fv_flat, fn_flat, phi_cell_, tau, bc_type_, bc_value_, emf_flux, last_face_current_);

  // Reconstruct cell J and Joule heating for post-treatment / Lorentz coupling.
  const DoubleVect& volumes = dvf.volumes();
  std::vector<double> vol_flat(static_cast<std::size_t>(ne_tot), 0.);
  for (int e = 0; e < ne_tot && e < volumes.size_array(); e++) vol_flat[static_cast<std::size_t>(e)] = volumes(e);

  std::vector<double> grad_phi;
  Ohm_potential_kernel::gradient_elements(ne_tot, ne_tot, dim, nfe, vol_flat, fv_flat, ef_flat, fn_flat,
                                          phi_cell_, bc_type_, bc_value_, grad_phi);
  Ohm_potential_kernel::current_density_elements(ne_tot, dim, sigma_cell_, grad_phi, last_emf_cell_, j_cell_);
  Ohm_potential_kernel::joule_heating_elements(ne_tot, dim, sigma_cell_, j_cell_, q_joule_cell_);

  update_post_fields();

  solution_ready_ = true;
  matrice_assembled_ = true;
}

void Equation_potentiel_electrique::update_post_fields()
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne = dvf.nb_elem();
  const int dim = Objet_U::dimension;

  if (champs_compris_.has_champ(Motcle("courant_ohmique")))
    {
      DoubleTab& v = ch_courant_ohmique_->valeurs();
      for (int e = 0; e < ne && e < v.dimension(0); e++)
        for (int d = 0; d < dim; d++)
          v(e, d) = (static_cast<std::size_t>(e) * dim + d < j_cell_.size()) ? j_cell_[static_cast<std::size_t>(e) * dim + d] : 0.;
      v.echange_espace_virtuel();
      ch_courant_ohmique_->changer_temps(schema_temps().temps_courant());
    }
  if (champs_compris_.has_champ(Motcle("puissance_joule")))
    {
      DoubleTab& v = ch_puissance_joule_->valeurs();
      for (int e = 0; e < ne && e < v.dimension(0); e++)
        v(e, 0) = (static_cast<std::size_t>(e) < q_joule_cell_.size()) ? q_joule_cell_[static_cast<std::size_t>(e)] : 0.;
      v.echange_espace_virtuel();
      ch_puissance_joule_->changer_temps(schema_temps().temps_courant());
    }
}

void Equation_potentiel_electrique::creer_champ(const Motcle& motlu)
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne = dvf.nb_elem();
  const int dim = Objet_U::dimension;

  if (motlu == "courant_ohmique")
    {
      if (!champs_compris_.has_champ(Motcle("courant_ohmique")))
        {
          ch_courant_ohmique_.typer("Champ_Fonc_Elem_PolyMAC");
          Champ_Fonc_Elem_PolyMAC& f = ref_cast(Champ_Fonc_Elem_PolyMAC, ch_courant_ohmique_.valeur());
          f.associer_domaine_dis_base(domaine_dis());
          f.nommer("courant_ohmique");
          f.fixer_nature_du_champ(Nature_du_champ::vectoriel);
          f.fixer_nb_comp(dim);
          f.fixer_nb_valeurs_nodales(ne);
          f.fixer_unite("A/m2");
          f.changer_temps(schema_temps().temps_courant());
          f.valeurs() = 0.;
          champs_compris_.ajoute_champ(ch_courant_ohmique_.valeur());
        }
      update_post_fields();
      return;
    }
  if (motlu == "puissance_joule")
    {
      if (!champs_compris_.has_champ(Motcle("puissance_joule")))
        {
          ch_puissance_joule_.typer("Champ_Fonc_Elem_PolyMAC");
          Champ_Fonc_Elem_PolyMAC& f = ref_cast(Champ_Fonc_Elem_PolyMAC, ch_puissance_joule_.valeur());
          f.associer_domaine_dis_base(domaine_dis());
          f.nommer("puissance_joule");
          f.fixer_nature_du_champ(Nature_du_champ::scalaire);
          f.fixer_nb_comp(1);
          f.fixer_nb_valeurs_nodales(ne);
          f.fixer_unite("W/m3");
          f.changer_temps(schema_temps().temps_courant());
          f.valeurs() = 0.;
          champs_compris_.ajoute_champ(ch_puissance_joule_.valeur());
        }
      update_post_fields();
      return;
    }
  Equation_base::creer_champ(motlu);
}

bool Equation_potentiel_electrique::has_champ(const Motcle& nom, OBS_PTR(Champ_base)& ref_champ) const
{
  if (nom == "courant_ohmique" || nom == "puissance_joule")
    {
      if (!champs_compris_.has_champ(nom))
        const_cast<Equation_potentiel_electrique*>(this)->creer_champ(nom);
      if (champs_compris_.has_champ(nom))
        { ref_champ = champs_compris_.get_champ(nom); return true; }
    }
  return Equation_base::has_champ(nom, ref_champ);
}

bool Equation_potentiel_electrique::has_champ(const Motcle& nom) const
{
  if (nom == "courant_ohmique" || nom == "puissance_joule") return true;
  return Equation_base::has_champ(nom);
}

const Champ_base& Equation_potentiel_electrique::get_champ(const Motcle& nom) const
{
  if (nom == "courant_ohmique" || nom == "puissance_joule")
    {
      if (!champs_compris_.has_champ(nom))
        const_cast<Equation_potentiel_electrique*>(this)->creer_champ(nom);
      return champs_compris_.get_champ(nom);
    }
  return Equation_base::get_champ(nom);
}

void Equation_potentiel_electrique::get_noms_champs_postraitables(Noms& nom, Option opt) const
{
  Equation_base::get_noms_champs_postraitables(nom, opt);
  Noms noms;
  noms.add("courant_ohmique");
  noms.add("puissance_joule");
  if (opt == DESCRIPTION)
    Cerr << "Equation_potentiel_electrique : " << noms << finl;
  else
    nom.add(noms);
}
