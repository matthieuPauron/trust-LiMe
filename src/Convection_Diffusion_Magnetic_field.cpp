/****************************************************************************
 * trust-LiMe — magnetic (induction) equation, standalone.
 * See Convection_Diffusion_Magnetic_field.h for the design notes.
 ****************************************************************************/

#include <Convection_Diffusion_Magnetic_field.h>
#include <Magnetic_turbulence_closure_kernel.h>
#include <Paroi_conductrice_magnetique.h>
#include <Dirichlet.h>
#include <Correction_Divergence_kernel.h>
#include <Array_tools.h>
#include <map>
#include <Champ_Fonc_MHD.h>
#include <Champ_Fonc_Somme.h>
#include <Champ_Fonc_Eta_Turbulent.h>
#include <Champ_Fonc_Somme_VEF.h>
#include <Champ_Fonc_Eta_Turbulent_VEF.h>
#include <Modele_turbulence_magnetique.h>
#include <Probleme_base.h>
#include <Discret_Thyd.h>
#include <Domaine_VEF.h>
#include <Param.h>
#include <Process.h>
#include <Champ_Inc_base.h>
#include <Champ_Don_base.h>
#include <Champ_Uniforme.h>
#include <Champ_Fonc_Tabule.h>
#include <Discretisation_base.h>
#include <Champ_Face_PolyMAC_MPFA.h>
#include <Fluide_base.h>
#include <Navier_Stokes_std.h>
#include <Navier_Stokes_Turbulent.h>
#include <Modele_turbulence_hyd_base.h>
#include <Domaine_VF.h>
#include <Domaine_Cl_dis_base.h>
#include <MD_Vector_tools.h>

Implemente_instanciable(Convection_Diffusion_Magnetic_field,
                        "Convection_Diffusion_Magnetic_field",
                        Convection_Diffusion_Temperature_base);
// XD Convection_Diffusion_Magnetic_field eqn_base Convection_Diffusion_Magnetic_field INHERITS_BRACE
// XD_CONT Standalone convection-diffusion (induction) equation for the magnetic field b:
// XD_CONT d b / d t + (u . grad) b - div(eta grad b) = 0.
// XD attr diffusivite_magnetique field_base diffusivite_magnetique REQ Magnetic diffusivity eta = 1/(mu0 sigma).
// XD attr diffusivite_turbulente_magnetique field_base diffusivite_turbulente_magnetique OPT Turbulent magnetic diffusivity eta_t. Folded into eta: uniform fields are summed into a uniform eta_eff at read time (Phase 1); non-uniform fields are summed point-wise into an effective field in completer() (Phase 2a).
// XD attr k_magnetique field_base k_magnetique OPT Turbulent kinetic energy k of the magnetic fluctuations (Phase 2b operand). Used with epsilon_magnetique to build eta_t = C_mu*k^2/eps/Pm_t.
// XD attr epsilon_magnetique field_base epsilon_magnetique OPT Dissipation rate epsilon of the magnetic fluctuations (Phase 2b operand).
// XD attr C_mu_magnetique floattant C_mu_magnetique OPT Constant C_mu for the magnetic eddy diffusivity (default 0.09).
// XD attr prandtl_turbulent_magnetique floattant prandtl_turbulent_magnetique OPT Turbulent magnetic Prandtl number Pm_t (default 1.0).
// XD attr vitesse_magnetique field_base vitesse_magnetique OPT Transporting velocity u (default: zero).
// XD attr nb_composantes entier nb_composantes OPT Number of transported components of the magnetic field (default: the
// XD_CONT space dimension). Use 1 for a single magnetic component.
// XD attr mu0 floattant mu0 OPT Magnetic permeability mu_0, used by the post-treatment fields
// XD_CONT (energie_magnetique, vecteur_poynting). Default: 1.
// XD attr rapport_charge_masse floattant rapport_charge_masse OPT Charge-to-mass ratio q/m for the
// XD_CONT pulsation_cyclotronique post-treatment field. Default: e/m_e = 1.75882001076e11 C/kg
// XD_CONT (electron mass, positron charge).
// XD attr correction_divergence rien correction_divergence OPT Opt-in per-step Hodge projection of b
// XD attr modele_turbulence_magnetique rien modele_turbulence_magnetique OPT Independent magnetic k-epsilon turbulence model block.
// XD_CONT enforcing Gauss' law (div b = 0) to solver tolerance. Block: correction_divergence {
// XD_CONT solveur_divergence ... frequence_correction n seuil_divergence s methode_correction m }.
// XD_CONT methode_correction: 'a_posteriori' (default: dense L assembly, +1e-12 relative diagonal
// XD_CONT shift, cold phi) or 'matricielle_petsc' (sparse band-limited L, constant nullspace
// XD_CONT declared on the PETSc matrix instead of shifted, warm-started phi, no regularization bias).
// XD attr vitesse_hydraulique rien vitesse_hydraulique OPT Two-way coupled mode: take the transporting
// XD_CONT velocity u from the Navier_Stokes_standard equation of the same problem. Mutually exclusive
// XD_CONT with vitesse_magnetique; requires Navier_Stokes_standard in the problem block.
// XD attr couplage_fort rien couplage_fort OPT Two-way mode only: iterate the magnetic/momentum Picard sweep
// XD_CONT within a time step until convergence (or nb_iterations_couplage).
// XD attr nb_iterations_couplage entier(into=["[1, 1000000]"]) nb_iterations_couplage OPT Max Picard sweeps per time step
// XD_CONT when couplage_fort is active (default 8).
// XD attr tolerance_couplage floattant tolerance_couplage OPT Relative convergence tolerance for the Picard sweep
// XD_CONT when couplage_fort is active (default 1.e-2).
// XD attr fail_fast_couplage rien fail_fast_couplage OPT Two-way mode only: when couplage_fort is active, stop the run
// XD_CONT (return a failed time step) if the Picard sweep does not converge. Default: off (warn and continue, but mark
// XD_CONT the step as non-converged).

/*! @brief Writes the object identity (standard TRUST I/O). */
Sortie& Convection_Diffusion_Magnetic_field::printOn(Sortie& os) const
{
  return Convection_Diffusion_Temperature_base::printOn(os);
}

/*! @brief Reads the magnetic equation data block.
 *
 *  Reuses the kernel reading machinery: after the inherited read (which reads
 *  diffusion/convection, sources, boundary and initial conditions), the
 *  transporting velocity is filled from the optional data field, and the mass
 *  solver coefficient is renamed.
 */
Entree& Convection_Diffusion_Magnetic_field::readOn(Entree& is)
{
  assert(the_magnetic_field_);
  Convection_Diffusion_Temperature_base::readOn(is);

  // The convection operator was associated with la_vitesse_transportante_
  // (a Champ_Inc) while the block was read; fill it now from the data field.
  if (vitesse_magnetique_)
    la_vitesse_transportante_->affecter(vitesse_magnetique_.valeur());

  // Two-way mode: vitesse_hydraulique excludes the data velocity.  (The
  // placeholder field stays zero: completer() rebinds the transport velocity
  // to the Navier-Stokes unknown once every equation is known.)
  if (vitesse_hydraulique_ && vitesse_magnetique_)
    Process::exit("Convection_Diffusion_Magnetic_field: 'vitesse_hydraulique' (velocity "
                  "taken from the Navier-Stokes equation) and 'vitesse_magnetique' "
                  "(data velocity) are mutually exclusive; keep only one of them.");

  // The magnetic equation is a pure evolution equation: d b / d t.  Its time
  // term must therefore use the identity mass matrix, i.e. no coefficient
  // field.  In particular, the previous value "magnetic_field" was the
  // *unknown's own name*, which made Solveur_Masse_base::appliquer() divide the
  // mass term by b: the scheme became nonlinear and the measured diffusion
  // rate diverged from eta (and from the analytic exp(-eta k^2 t)).
  if (solveur_masse)
    solveur_masse->set_name_of_coefficient_temporel("no_coeff");

  // Induction turbulence: fold a turbulent magnetic diffusivity into an
  // effective diffusivity eta_eff = eta + eta_t.
  //   Phase 1: both fields uniform -> summed into a uniform Champ_Uniforme here.
  //   Phase 2a: non-uniform fields -> summed point-wise in completer() into a
  //   Champ_Fonc_Somme (eta_eff(x) = eta(x) + eta_t(x)).
  if (diffusivite_turbulente_magnetique_)
    {
      const Champ_Uniforme* eta_u = dynamic_cast<const Champ_Uniforme*>(&diffusivite_magnetique_.valeur());
      const Champ_Uniforme* etat_u = dynamic_cast<const Champ_Uniforme*>(&diffusivite_turbulente_magnetique_.valeur());
      if (eta_u && etat_u)
        {
          const double eta = eta_u->valeurs()(0, 0);
          const double etat = etat_u->valeurs()(0, 0);
          diffusivite_effective_.typer("Champ_Uniforme");
          Champ_Uniforme& eff = ref_cast(Champ_Uniforme, diffusivite_effective_.valeur());
          eff.valeurs().resize(1, 1);
          eff.valeurs()(0, 0) = eta + etat;
          Cerr << "Convection_Diffusion_Magnetic_field: turbulent magnetic diffusivity folded, "
               << "eta_eff = " << (eta + etat) << " (eta=" << eta << ", eta_t=" << etat
               << ") into " << diffusivite_effective_.valeur().que_suis_je() << finl;
        }
      else
        {
          Cerr << "Convection_Diffusion_Magnetic_field: 'diffusivite_turbulente_magnetique' "
               << "non-uniform case deferred to completer() (Phase 2a point-wise fold)." << finl;
        }
    }

  return is;
}

/*! @brief Reads the optional `correction_divergence { ... }` block. */
int Convection_Diffusion_Magnetic_field::lire_motcle_non_standard(const Motcle& mot, Entree& is)
{
  if (mot == "correction_divergence")
    {
      Cerr << "Reading correction_divergence block" << finl;
      correction_divergence_ = true;
      Motcle accouverte = "{", accfermee = "}";
      Motcle motbidon;
      is >> motbidon;
      if (motbidon != accouverte)
        {
          Cerr << "Convection_Diffusion_Magnetic_field: '{' expected after correction_divergence." << finl;
          Process::exit();
        }
      Motcle le_cas;
      is >> le_cas;
      while (le_cas != accfermee)
        {
          if (le_cas == "solveur_divergence")
            {
              Cerr << "Reading and typing of divergence solver : " << finl;
              is >> solveur_divergence_;
              Cerr << "Divergence solver type : " << solveur_divergence_->que_suis_je() << finl;
              solveur_divergence_.nommer("solveur_divergence");
              solveur_divergence_lu_ = true;
            }
          else if (le_cas == "frequence_correction")
            is >> frequence_correction_;
          else if (le_cas == "seuil_divergence")
            is >> seuil_divergence_;
          else if (le_cas == "methode_correction")
            {
              is >> methode_correction_;
              if (methode_correction_ != "a_posteriori" && methode_correction_ != "matricielle_petsc")
                {
                  Cerr << "Convection_Diffusion_Magnetic_field: methode_correction must be "
                       << "'a_posteriori' or 'matricielle_petsc' (read: '" << methode_correction_ << "')." << finl;
                  Process::exit();
                }
            }
          else
            {
              Cerr << "Unknown keyword in correction_divergence block: " << le_cas << finl;
              Process::exit();
            }
          is >> le_cas;
        }
      Cerr << "correction_divergence enabled (methode=" << methode_correction_
           << ", freq=" << frequence_correction_
           << ", seuil=" << seuil_divergence_ << ")." << finl;
      return 1;
    }
  if (mot == "modele_turbulence_magnetique")
    {
      if (modele_turbulence_magnetique_)
        Process::exit("Convection_Diffusion_Magnetic_field: duplicate modele_turbulence_magnetique block.");
      modele_turbulence_magnetique_.typer("Modele_turbulence_magnetique");
      is >> modele_turbulence_magnetique_.valeur();
      return 1;
    }
  return Convection_Diffusion_Temperature_base::lire_motcle_non_standard(mot, is);
}

/*! @brief Registers the magnetic keywords on top of the inherited ones. */
void Convection_Diffusion_Magnetic_field::set_param(Param& param) const
{
  Convection_Diffusion_Temperature_base::set_param(param);
  // NOTE: `diffusivite_magnetique` must appear before `diffusion` in the data
  // file (it is queried when the diffusion operator is read).
  param.ajouter("diffusivite_magnetique", &diffusivite_magnetique_);
  param.ajouter("diffusivite_turbulente_magnetique", &diffusivite_turbulente_magnetique_);
  // Phase 2b: build eta_t = C_mu*k^2/eps/Pm_t from k, eps fields.
  param.ajouter("k_magnetique", &k_magnetique_);
  param.ajouter("epsilon_magnetique", &epsilon_magnetique_);
  param.ajouter("C_mu_magnetique", &C_mu_magnetique_);
  param.ajouter("prandtl_turbulent_magnetique", &prandtl_turbulent_magnetique_);
  param.ajouter_flag("realizable_C_mu_magnetique", &realizable_C_mu_magnetique_);
  param.ajouter_non_std("modele_turbulence_magnetique", (this));
  param.ajouter("vitesse_magnetique", &vitesse_magnetique_);
  // Constants consumed by the post-treatment fields (Champ_Fonc_MHD) only;
  // they have no influence on the transport itself.  See
  // docs/content/model.md ("Post-treatment fields") for the conventions.
  param.ajouter("mu0", &mu0_);
  param.ajouter("rapport_charge_masse", &rapport_charge_masse_);
  // Two-way coupled low-Rm mode: the transporting velocity is the velocity
  // unknown of the Navier_Stokes_standard equation of the same problem.
  // Bare flag keyword (Param::ajouter_flag, like the kernel's
  // postraiter_gradient_pression_sans_masse).  The actual binding is deferred
  // to completer(): the optional Navier-Stokes equation does not exist yet
  // while this block is read (Probleme_base::read_optional_equations).
  param.ajouter_flag("vitesse_hydraulique", &vitesse_hydraulique_);
  // Strong (Picard) coupling within the two-way mode (opt-in).
  param.ajouter_flag("couplage_fort", &couplage_fort_);
  param.ajouter("nb_iterations_couplage", &nb_iterations_couplage_);
  param.ajouter("tolerance_couplage", &tolerance_couplage_);
  param.ajouter_flag("fail_fast_couplage", &fail_fast_couplage_);
  // Gauss' law enforcement (opt-in per-step Hodge projection of b).
  param.ajouter_non_std("correction_divergence", (this));
  param.ajouter("frequence_correction", &frequence_correction_);
  param.ajouter("seuil_divergence", &seuil_divergence_);
  param.ajouter("methode_correction", &methode_correction_);
  // NOTE: `nb_composantes` is NOT an equation keyword: it must be known before
  // the equations are discretised, so it is read at the *problem* level by
  // Pb_MHD::readOn() (ahead of the medium) and pushed here via
  // set_nb_composantes().
}

/*! @brief Builds the unknown and the transporting velocity fields.
 *
 *  Current scope: up to `dimension` transported components
 *  ("magnetic_field"), discretised with the concentration (multi-scalar
 *  concentration) machinery of Discret_Thyd.
 */
void Convection_Diffusion_Magnetic_field::discretiser()
{
  const Discret_Thyd& dis = ref_cast(Discret_Thyd, discretisation());
  Cerr << "Magnetic field equation discretization" << finl;

  // Nb_composantes must be known before discretisation (read at the problem
  // level by Pb_MHD::readOn()); default: one component per space direction.
  if (nb_composantes_ < 0)
    nb_composantes_ = dimension;
  if (nb_composantes_ < 1 or nb_composantes_ > dimension)
    Process::exit("Convection_Diffusion_Magnetic_field: nb_composantes must be "
                  "between 1 and the space dimension.");
  // Magnetic field: one scalar component.
  dis.concentration(schema_temps(), domaine_dis(), the_magnetic_field_,
                    nb_composantes_, "magnetic_field");
  champs_compris_.ajoute_champ(the_magnetic_field_);

  // Transporting velocity: a vector field, zero unless overridden by data.
  dis.vitesse(schema_temps(), domaine_dis(), la_vitesse_transportante_, 1);
  la_vitesse_transportante_->nommer("vitesse_magnetique");
  // The transporting velocity is not the unknown of any equation, but the
  // convection operator queries its equation() (through MorEqn) to reach the
  // boundary-condition descriptors (Champ_Face_base::init_fcl).  Associate it
  // with this equation, exactly as the unknown is associated by the kernel.
  la_vitesse_transportante_->associer_eqn(*this);

  Equation_base::discretiser();

  Cerr << "Convection_Diffusion_Magnetic_field::discretiser() ok" << finl;
}

/*! @brief The magnetic diffusivity eta (required keyword `diffusivite_magnetique`).
 *
 *  @return the diffusivity field; the process exits cleanly when the keyword
 *          was omitted (it cannot be defaulted: it sets the physical decay
 *          rate of the equation).
 */
const Champ_Don_base& Convection_Diffusion_Magnetic_field::diffusivite_pour_transport() const
{
  if (diffusivite_effective_)
    return diffusivite_effective_.valeur();
  if (!diffusivite_magnetique_)
    Process::exit("Convection_Diffusion_Magnetic_field: the keyword 'diffusivite_magnetique' "
                  "(magnetic diffusivity eta) is required and must be given before 'diffusion'.");
  return diffusivite_magnetique_.valeur();
}

/*! @brief Diffusivity used by the time-step stability estimate: eta. */
const Champ_base& Convection_Diffusion_Magnetic_field::diffusivite_pour_pas_de_temps() const
{
  if (diffusivite_effective_)
    return diffusivite_effective_.valeur();
  return diffusivite_pour_transport();
}

/*! @brief The transporting velocity u handed to the convection operator. */
const Champ_base& Convection_Diffusion_Magnetic_field::vitesse_pour_transport() const
{
  if (!la_vitesse_transportante_)
    Process::exit("Convection_Diffusion_Magnetic_field: transporting velocity not discretized.");
  return la_vitesse_transportante_.valeur();
}

/*! @brief Finds the Navier-Stokes equation of the hosting problem, if any.
 *
 *  Same walk as Terme_Source_Lorentz::associer_pb(): scan the problem's
 *  equations (index 0 is this magnetic equation, the optional equations
 *  follow) and keep the first Navier_Stokes_std.  Only meaningful once
 *  every equation has been read; the result is cached in eq_ns_.
 *
 *  @return the Navier-Stokes equation, or nullptr in standalone problems.
 */
const Navier_Stokes_std* Convection_Diffusion_Magnetic_field::eq_navier_stokes() const
{
  if (eq_ns_)
    return &eq_ns_.valeur();
  const int nb_eq = probleme().nombre_d_equations();
  for (int i = 0; i < nb_eq; i++)
    {
      const Equation_base& eqn = probleme().equation(i);
      if (sub_type(Navier_Stokes_std, eqn))
        {
          eq_ns_ = ref_cast(Navier_Stokes_std, eqn);
          return &eq_ns_.valeur();
        }
    }
  return nullptr;
}

/*! @brief Completes the equation, then binds the two-way transport velocity.
 *
 *  In the two-way mode (keyword `vitesse_hydraulique`), the (zero)
 *  placeholder velocity that served the read-time association is replaced by
 *  the velocity unknown of the Navier-Stokes equation of the same problem.
 *
 *  Why here and not at read time: in Pb_MHD / Pb_MHD_Turbulent the momentum
 *  equation is equation 0 and is read *before* the magnetic block, but the
 *  binding is still deferred to completer() so that a standalone Pb_Induction
 *  (no momentum equation at all) is handled by the same code path.  completer()
 *  runs once every equation is known.
 *
 *  Both the equation-level pointer (associer_vitesse, used by the
 *  vitesse_transportante() consumers such as the induction_stretching
 *  source) and the convection operator are re-bound below; the PolyMAC
 *  evaluator re-references the velocity values array on every flux
 *  evaluation (Eval_Conv_PolyMAC_CDO::mettre_a_jour), so the operator
 *  always reads the current NS velocity slot.
 */
void Convection_Diffusion_Magnetic_field::completer()
{
  if (!magnetic_turbulence_provider_configuration_valid(
        static_cast<bool>(diffusivite_turbulente_magnetique_),
        static_cast<bool>(k_magnetique_), static_cast<bool>(epsilon_magnetique_), false,
        static_cast<bool>(modele_turbulence_magnetique_)))
    Process::exit("Convection_Diffusion_Magnetic_field: choose exactly one complete turbulent-diffusivity provider (eta_t, k/epsilon, hydraulic fallback, or the independent magnetic model).");

  Convection_Diffusion_Temperature_base::completer();

  // Discretise a derived molecular magnetic diffusivity eta (Champ_Fonc_Tabule /
  // Champ_Fonc_Fonction, e.g. a temperature-dependent eta(T)) now that the
  // hosting problem is fully known: nommer_completer_champ_physique creates its
  // discretised counterpart (modifier_champ_tabule) and binds it to the parameter
  // field (e.g. the solved temperature field of a Pb_MHD_Thermal problem).
  // Guarded so standalone problems (no temperature field) do not crash.
  if (diffusivite_magnetique_
      && sub_type(Champ_Fonc_Tabule, diffusivite_magnetique_.valeur())
      && probleme().has_champ("temperature"))
    {
      const Discretisation_base& d = discretisation();
      d.nommer_completer_champ_physique(domaine_dis(), "diffusivite_magnetique",
                                        "m2/s", diffusivite_magnetique_.valeur(), probleme());
    }
  if (diffusivite_magnetique_)
    champs_compris_.ajoute_champ(diffusivite_magnetique_);

  // Phase 4: if no explicit k/eps fields but a hydraulic turbulence model is
  // present on the Navier-Stokes equation, grab its k and epsilon fields and
  // build eta_t = C_mu*k^2/eps/Pm_t (TrioCFD k-eps).
  if (vitesse_hydraulique_ && !k_magnetique_ && !epsilon_magnetique_ && !diffusivite_turbulente_magnetique_
      && !modele_turbulence_magnetique_)
    {
      const Navier_Stokes_std* ns = eq_navier_stokes();
      const Navier_Stokes_Turbulent* nst = dynamic_cast<const Navier_Stokes_Turbulent*>(ns);
      if (nst)
        {
          const Modele_turbulence_hyd_base& mt = nst->modele_turbulence();
          OBS_PTR(Champ_base) k_ref, e_ref;
          bool has_k = mt.has_champ("k", k_ref) || mt.has_champ("K", k_ref);
          bool has_e = mt.has_champ("epsilon", e_ref) || mt.has_champ("eps", e_ref) || mt.has_champ("Epsilon", e_ref);
          int kc = 0, ec = 0;
          if (!has_k || !has_e)
            {
              // Fall back to the 2-component K_Eps transport field.
              OBS_PTR(Champ_base) ke;
              if (mt.has_champ("K_Eps", ke))
                {
                  k_ref = ke;
                  e_ref = ke;
                  has_k = has_e = true;
                  kc = 0;
                  ec = 1;
                }
            }
          if (has_k && has_e)
            {
              // Build the eddy field directly (operands are OBS_PTR -> Champ_base&).
              OWN_PTR(Champ_Fonc_base) eddy;
              if (sub_type(Domaine_VEF, domaine_dis()))
                {
                  eddy.typer("Champ_Fonc_Eta_Turbulent_VEF");
                  Champ_Fonc_Eta_Turbulent_VEF& e = ref_cast(Champ_Fonc_Eta_Turbulent_VEF, eddy.valeur());
                  e.configurer(*this, k_ref.valeur(), kc, e_ref.valeur(), ec,
                               C_mu_magnetique_, prandtl_turbulent_magnetique_,
                               realizable_C_mu_magnetique_);
                }
              else
                {
                  eddy.typer("Champ_Fonc_Eta_Turbulent");
                  Champ_Fonc_Eta_Turbulent& e = ref_cast(Champ_Fonc_Eta_Turbulent, eddy.valeur());
                  e.configurer(*this, k_ref.valeur(), kc, e_ref.valeur(), ec,
                               C_mu_magnetique_, prandtl_turbulent_magnetique_,
                               realizable_C_mu_magnetique_);
                }
              diffusivite_turbulente_magnetique_ = eddy;
              champs_compris_.ajoute_champ(diffusivite_turbulente_magnetique_);
              // Evaluate the field once and report its range: a spatially
              // varying hydraulic k/eps must show up as a non-uniform eta_t.
              diffusivite_turbulente_magnetique_->mettre_a_jour(inconnue().temps());
              const DoubleTab& etav = diffusivite_turbulente_magnetique_->valeurs();
              double eta_min = 0., eta_max = 0.;
              if (etav.size() > 0)
                {
                  eta_min = eta_max = etav(0, 0);
                  for (int i = 0; i < etav.dimension(0); i++)
                    for (int c = 0; c < etav.dimension(1); c++)
                      {
                        if (etav(i, c) < eta_min) eta_min = etav(i, c);
                        if (etav(i, c) > eta_max) eta_max = etav(i, c);
                      }
                }
              Cerr << "Convection_Diffusion_Magnetic_field: hydraulic turbulence model detected, "
                   << "using its k/epsilon for the magnetic eddy diffusivity "
                   << "(eta_t in [" << eta_min << ", " << eta_max << "], field "
                   << diffusivite_turbulente_magnetique_.valeur().que_suis_je() << ")." << finl;
            }
        }
    }

  // Phase 2b: build eta_t = C_mu*k^2/eps/Pm_t from k, epsilon fields (if given)
  // and store it as diffusivite_turbulente_magnetique_, so the Phase 2a fold below
  // handles the rest.
  if (k_magnetique_ && epsilon_magnetique_ && !diffusivite_turbulente_magnetique_)
    {
      OWN_PTR(Champ_Fonc_base) eddy;
      if (sub_type(Domaine_VEF, domaine_dis()))
        {
          eddy.typer("Champ_Fonc_Eta_Turbulent_VEF");
          Champ_Fonc_Eta_Turbulent_VEF& e = ref_cast(Champ_Fonc_Eta_Turbulent_VEF, eddy.valeur());
          e.configurer(*this, k_magnetique_.valeur(), k_magnetique_comp_,
                       epsilon_magnetique_.valeur(), epsilon_magnetique_comp_,
                       C_mu_magnetique_, prandtl_turbulent_magnetique_,
                       realizable_C_mu_magnetique_);
        }
      else
        {
          eddy.typer("Champ_Fonc_Eta_Turbulent");
          Champ_Fonc_Eta_Turbulent& e = ref_cast(Champ_Fonc_Eta_Turbulent, eddy.valeur());
          e.configurer(*this, k_magnetique_.valeur(), k_magnetique_comp_,
                       epsilon_magnetique_.valeur(), epsilon_magnetique_comp_,
                       C_mu_magnetique_, prandtl_turbulent_magnetique_,
                       realizable_C_mu_magnetique_);
        }
      diffusivite_turbulente_magnetique_ = eddy;
      champs_compris_.ajoute_champ(diffusivite_turbulente_magnetique_);
      Cerr << "Convection_Diffusion_Magnetic_field: built turbulent magnetic diffusivity "
           << "eta_t = C_mu*k^2/eps/Pm_t (C_mu=" << C_mu_magnetique_
           << ", Pm_t=" << prandtl_turbulent_magnetique_ << ", field "
           << diffusivite_turbulente_magnetique_.valeur().que_suis_je() << ")." << finl;
    }

  // Phase 2 induction turbulence: when a turbulent magnetic diffusivity was given
  // but could not be folded at readOn (non-uniform fields), build an effective
  // diffusivity field eta_eff(x) = eta(x) + eta_t(x) as a point-wise sum.
  if (diffusivite_turbulente_magnetique_ && !diffusivite_effective_)
    {
      const Champ_Uniforme* eta_u = dynamic_cast<const Champ_Uniforme*>(&diffusivite_magnetique_.valeur());
      const Champ_Uniforme* etat_u = dynamic_cast<const Champ_Uniforme*>(&diffusivite_turbulente_magnetique_.valeur());
      if (!(eta_u && etat_u))
        {
          OWN_PTR(Champ_Fonc_base) somme;
          if (sub_type(Domaine_VEF, domaine_dis()))
            {
              somme.typer("Champ_Fonc_Somme_VEF");
              Champ_Fonc_Somme_VEF& s = ref_cast(Champ_Fonc_Somme_VEF, somme.valeur());
              s.configurer(*this, diffusivite_magnetique_.valeur(),
                           diffusivite_turbulente_magnetique_.valeur());
            }
          else
            {
              somme.typer("Champ_Fonc_Somme");
              Champ_Fonc_Somme& s = ref_cast(Champ_Fonc_Somme, somme.valeur());
              s.configurer(*this, diffusivite_magnetique_.valeur(),
                           diffusivite_turbulente_magnetique_.valeur());
            }
          diffusivite_effective_ = somme;
          // Register so the problem-level update keeps its values fresh.
          champs_compris_.ajoute_champ(diffusivite_effective_);
          // Re-bind the diffusion operator to the effective (non-uniform) diffusivity,
          // since the base class already associated it with the molecular eta.
          diffusivite_effective_->mettre_a_jour(inconnue().temps());
          terme_diffusif.associer_diffusivite(diffusivite_effective_.valeur());
          terme_diffusif.valeur().associer_diffusivite(diffusivite_effective_.valeur());
          terme_diffusif.associer_diffusivite_pour_pas_de_temps(diffusivite_effective_.valeur());
          Cerr << "Convection_Diffusion_Magnetic_field: turbulent magnetic diffusivity folded "
               << "(non-uniform) into eta_eff = eta + eta_t (field "
               << diffusivite_effective_.valeur().que_suis_je() << ")." << finl;
        }
    }

  if (modele_turbulence_magnetique_)
    {
      if (diffusivite_turbulente_magnetique_ || k_magnetique_ || epsilon_magnetique_)
        Process::exit("Convection_Diffusion_Magnetic_field: modele_turbulence_magnetique is mutually exclusive with explicit eta_t or k/epsilon fields.");
      modele_turbulence_magnetique_->completer(*this);
      OWN_PTR(Champ_Fonc_base) somme;
      if (sub_type(Domaine_VEF, domaine_dis()))
        {
          somme.typer("Champ_Fonc_Somme_VEF");
          Champ_Fonc_Somme_VEF& s = ref_cast(Champ_Fonc_Somme_VEF, somme.valeur());
          s.configurer(*this, diffusivite_magnetique_.valeur(), modele_turbulence_magnetique_->eta_t());
        }
      else
        {
          somme.typer("Champ_Fonc_Somme");
          Champ_Fonc_Somme& s = ref_cast(Champ_Fonc_Somme, somme.valeur());
          s.configurer(*this, diffusivite_magnetique_.valeur(), modele_turbulence_magnetique_->eta_t());
        }
      diffusivite_effective_ = somme;
      champs_compris_.ajoute_champ(diffusivite_effective_);
      champs_compris_.ajoute_champ(modele_turbulence_magnetique_->eta_t());
      champs_compris_.ajoute_champ(modele_turbulence_magnetique_->diffusivite_k());
      champs_compris_.ajoute_champ(modele_turbulence_magnetique_->diffusivite_epsilon());
      // Populate the derived fields before the time-step stability estimate.
      modele_turbulence_magnetique_->eta_t().mettre_a_jour(inconnue().temps());
      modele_turbulence_magnetique_->diffusivite_k().mettre_a_jour(inconnue().temps());
      modele_turbulence_magnetique_->diffusivite_epsilon().mettre_a_jour(inconnue().temps());
      diffusivite_effective_->mettre_a_jour(inconnue().temps());
      terme_diffusif.associer_diffusivite(diffusivite_effective_.valeur());
      terme_diffusif.valeur().associer_diffusivite(diffusivite_effective_.valeur());
      terme_diffusif.associer_diffusivite_pour_pas_de_temps(diffusivite_effective_.valeur());
      // Report the eta_t range, mirroring the hydraulic path, so validation
      // notebooks can check the closure's contribution.
      {
        const DoubleTab& etav = modele_turbulence_magnetique_->eta_t().valeurs();
        double emin = 0., emax = 0.;
        if (etav.size() > 0)
          {
            emin = emax = etav(0,0);
            for (int i=0; i<etav.dimension(0); i++)
              for (int c=0; c<etav.dimension(1); c++) { if (etav(i,c)<emin) emin=etav(i,c); if (etav(i,c)>emax) emax=etav(i,c); }
          }
        Cerr << "Convection_Diffusion_Magnetic_field: independent magnetic k-epsilon model active; "
             << "using eta_eff = eta + eta_t (eta_t in [" << emin << ", " << emax
             << "], fields " << modele_turbulence_magnetique_->eta_t().que_suis_je()
             << " / " << diffusivite_effective_.valeur().que_suis_je() << ")." << finl;
      }
    }

  if (!vitesse_hydraulique_)
    return;

  const Navier_Stokes_std* ns = eq_navier_stokes();
  if (!ns)
    {
      Cerr << "Convection_Diffusion_Magnetic_field: the keyword 'vitesse_hydraulique'" << finl;
      Cerr << "requires a momentum equation in the same problem: Navier_Stokes_standard" << finl;
      Cerr << "in Pb_MHD, or Navier_Stokes_turbulent in Pb_MHD_Turbulent." << finl;
      Process::exit();
    }

  // Rebind the equation-level pointer and the convection operator to the
  // solved velocity.  TRAP (found by the TwoWayFeedback calibration): the
  // Operateur_Conv *wrapper*'s associer_vitesse() only stores its own
  // la_vitesse observer; the forward to the underlying operator happens
  // once, in Operateur_Conv::typer() (read time, with the placeholder).
  // After typer(), the operator must be re-bound through
  // Operateur_Conv_base::associer_vitesse(), i.e. terme_convectif.valeur(),
  // or it keeps evaluating with the placeholder velocity.  The wrapper call
  // is kept for its record: vitesse() is re-read if the operator is ever
  // re-typed.  With a 'convection negligeable' operator both calls are
  // no-ops, but the equation-level pointer is still rebound, so the sources
  // see the NS velocity.
  associer_vitesse(ns->vitesse());
  terme_convectif.associer_vitesse(ns->vitesse());
  terme_convectif.valeur().associer_vitesse(ns->vitesse());

  // Drop the one-time caches possibly built against the placeholder so that
  // vitesse_aux_elements() / gradient_vitesse_elements() (and the
  // u-dependent post-treatment fields: helicite_cinetique,
  // nombre_de_reynolds_magnetique, ...) rebuild against the NS velocity.
  // Defensive: in practice the first preparation happens after completer()
  // (all consumers are lazy, post-read) — do not remove.
  vitesse_aux_preparees_ = false;
  gradient_vitesse_ = OWN_PTR(Champ_Fonc_base)();

  Cerr << "Convection_Diffusion_Magnetic_field: two-way coupling enabled, transporting "
       << "velocity taken from the " << ns->que_suis_je() << " equation." << finl;
}

const Modele_turbulence_magnetique* Convection_Diffusion_Magnetic_field::modele_turbulence_magnetique() const
{
  return modele_turbulence_magnetique_ ? &modele_turbulence_magnetique_.valeur() : nullptr;
}

/*! @brief Reuses the kernel scalar (thermal) boundary conditions.
 *
 *  Reporting "Thermique" makes the standard scalar CLs compatible
 *  (Cond_lim_base::compatible_avec_eqn).  Dedicated magnetic CLs are deferred.
 */
const Motcle& Convection_Diffusion_Magnetic_field::domaine_application() const
{
  static Motcle domaine = "Thermique";
  return domaine;
}

// ---------------------------------------------------------------------------
// Post-treatment fields
// ---------------------------------------------------------------------------

/*! @brief Maps a post-treatment field name to its storage member.
 *
 *  Returns nullptr when `nom` is not one of the 7 derived MHD fields.  A
 *  component request (e.g. "vecteur_poynting_x") is mapped to the full field.
 */
const OWN_PTR(Champ_Fonc_base)* Convection_Diffusion_Magnetic_field::champ_postraitable(const Motcle& nom) const
{
  if (nom == "pulsation_cyclotronique")
    return &ch_pulsation_cyclotronique_;
  if (nom == "energie_magnetique")
    return &ch_energie_magnetique_;
  if (nom == "helicite_croisee")
    return &ch_helicite_croisee_;
  if (nom == "helicite_cinetique")
    return &ch_helicite_cinetique_;
  if (nom == "nombre_de_reynolds_magnetique")
    return &ch_reynolds_magnetique_;
  if (nom == "nombre_de_prandtl_magnetique")
    return &ch_prandtl_magnetique_;
  if (nom == "tension_magnetique")
    return &ch_tension_magnetique_;
  if (nom == "rotationnel_magnetique")
    return &ch_rotationnel_magnetique_;
  if (nom == "divergence_magnetique")
    return &ch_divergence_magnetique_;
  if (nom == "courant_magnetique")
    return &ch_courant_magnetique_;
  if (nom == "force_lorentz")
    return &ch_force_lorentz_;
  // Vector field and its components ("vecteur_poynting_x", ...).
  if (nom.debute_par("vecteur_poynting"))
    return &ch_vecteur_poynting_;
  return nullptr;
}

/*! @brief Non-const overload (see the const one); used by creer_champ(). */
OWN_PTR(Champ_Fonc_base)* Convection_Diffusion_Magnetic_field::champ_postraitable(const Motcle& nom)
{
  // Owns and mutates the members, so this overload is used by creer_champ().
  const Convection_Diffusion_Magnetic_field& me = *this;
  return const_cast<OWN_PTR(Champ_Fonc_base)*>(me.champ_postraitable(nom));
}

/*! @brief True when `nom` names one of the derived MHD fields.
 *
 *  @param[in] nom field name (base name or component name).
 *  @return true if the name is a post-treatment field of this equation.
 */
bool Convection_Diffusion_Magnetic_field::est_champ_postraitable(const Motcle& nom) const
{
  return champ_postraitable(nom) != nullptr;
}

/*! @brief Reports our derived fields (route through get_champ() so that the
 *         values are recomputed when stale).
 *
 *  The kernel post-processing paths resolve a field via
 *  Probleme_base::get_champ() -> Equation_base::has_champ(nom, ref), whose
 *  default implementation returns the registered field *without* recomputing
 *  it.  Recomputing happens here instead (same pattern as
 *  Navier_Stokes_std::has_champ).
 */
bool Convection_Diffusion_Magnetic_field::has_champ(const Motcle& nom, OBS_PTR(Champ_base)& ref_champ) const
{
  const OWN_PTR(Champ_Fonc_base)* champp = champ_postraitable(nom);
  if (champp and *champp)
    {
      ref_champ = get_champ(nom);
      return true;
    }
  return Convection_Diffusion_Temperature_base::has_champ(nom, ref_champ);
}

/*! @brief Field-existence query for the derived MHD fields. */
bool Convection_Diffusion_Magnetic_field::has_champ(const Motcle& nom) const
{
  if (est_champ_postraitable(nom))
    return true;
  return Convection_Diffusion_Temperature_base::has_champ(nom);
}

/*! @brief Lazily creates the requested derived field and registers it.
 *
 *  Called through Probleme_base::creer_champ() while the Postraitement block
 *  is being read (both the `champs { ... }` and the `Sondes { ... }` paths).
 *  The u-dependent fields also trigger the one-time preparation of the
 *  velocity auxiliary element values (and of the element gradient), exactly
 *  like the induction_stretching source term (see docs/content/dev_corner/kernel_reuse.md).
 */
void Convection_Diffusion_Magnetic_field::creer_champ(const Motcle& motlu)
{
  Convection_Diffusion_Temperature_base::creer_champ(motlu);

  OWN_PTR(Champ_Fonc_base)* champp = champ_postraitable(motlu);
  if (!champp or *champp)
    return;                                        // not ours, or already created

  // A component request ("vecteur_poynting_x") creates the full base field.
  const Motcle kind = motlu.debute_par("vecteur_poynting") ? Motcle("vecteur_poynting") : motlu;

  // The grad-b based post-treatment fields act on the full vector magnetic field.
  // The scalar model (nb_composantes 1) transports a single component and their
  // complete form is not meaningful, so they are rejected rather than
  // silently emitted (mirrors Champ_Fonc_MHD's calculer() guard).
  const bool champ_grad_b = (kind == "tension_magnetique" || kind == "rotationnel_magnetique"
                             || kind == "divergence_magnetique" || kind == "courant_magnetique"
                             || kind == "force_lorentz");
  if (champ_grad_b && nb_composantes() != dimension)
    {
      Cerr << "Convection_Diffusion_Magnetic_field: the post-treatment field '"
           << kind << "' requires a full vector magnetic field "
           << "(nb_composantes = dimension in the problem block), while this "
           << "case transports nb_composantes = " << nb_composantes()
           << ".  Please set nb_composantes accordingly or drop the field "
           << "from the Postraitement block." << finl;
      Process::exit();
    }

  champp->typer("Champ_Fonc_MHD");

  Champ_Fonc_MHD& ch = ref_cast(Champ_Fonc_MHD, champp->valeur());
  ch.configurer(*this, kind);
  champs_compris_.ajoute_champ(*champp);
}

/*! @brief Serves the derived fields, recomputing them if stale.
 *
 *  Every consumer (Postraitement's `champs` / `Sondes` / `Statistiques`
 *  machinery) goes through Probleme_base::get_champ -> equation get_champ, so
 *  recomputing here (when the field's time differs from the unknown's time)
 *  covers every read path.
 */
const Champ_base& Convection_Diffusion_Magnetic_field::get_champ(const Motcle& nom) const
{
  const OWN_PTR(Champ_Fonc_base)* champp = champ_postraitable(nom);
  if (champp and *champp)
    {
      Champ_Fonc_MHD& ch = ref_cast_non_const(Champ_Fonc_MHD, champp->valeur());
      if (ch.temps() != inconnue().temps())
        ch.mettre_a_jour(inconnue().temps());
      // else: values already computed for this time step.
      return Convection_Diffusion_Temperature_base::get_champ(nom);
    }

  return Convection_Diffusion_Temperature_base::get_champ(nom);
}

/*! @brief Advertises the derived fields so that the Postraitement/Sondes
 *         machinery recognises their names (set_noms_champs_postraitables()
 *         runs *before* the fields are created).
 */
void Convection_Diffusion_Magnetic_field::get_noms_champs_postraitables(Noms& nom, Option opt) const
{
  Convection_Diffusion_Temperature_base::get_noms_champs_postraitables(nom, opt);

  Noms noms_compris;
  noms_compris.add("pulsation_cyclotronique");
  noms_compris.add("energie_magnetique");
  noms_compris.add("vecteur_poynting");
  noms_compris.add("helicite_croisee");
  noms_compris.add("helicite_cinetique");
  noms_compris.add("nombre_de_reynolds_magnetique");
  noms_compris.add("nombre_de_prandtl_magnetique");
  noms_compris.add("tension_magnetique");
  noms_compris.add("rotationnel_magnetique");
  noms_compris.add("divergence_magnetique");
  noms_compris.add("courant_magnetique");
  noms_compris.add("force_lorentz");

  if (opt == DESCRIPTION)
    Cerr << que_suis_je() << " : " << noms_compris << finl;
  else
    nom.add(noms_compris);
}

/*! @brief Requests the velocity element values (auxiliary variables) on the
 *         transporting face field; idempotent.
 *
 *  grad_Champ_Face_PolyMAC_MPFA::calc_gradfve() and valeur_aux_elems() read
 *  the velocity's element values from the extended rows [nb_faces_tot + e*dim
 *  + d].  Those rows only exist after init_auxiliary_variables(); with an
 *  Elem unknown nobody requests them, so they must be requested here
 *  explicitly or the reads return out-of-bounds garbage (see
 *  docs/content/dev_corner/kernel_reuse.md "Getting a velocity gradient for free").
 */
void Convection_Diffusion_Magnetic_field::preparer_vitesse_aux_elems() const
{
  if (vitesse_aux_preparees_)
    return;
  // Act on the *effective* transport velocity: the base vitesse_transportante()
  // is the data placeholder in standalone mode and the Navier-Stokes unknown
  // once completer() has rebound it (two-way mode, vitesse_hydraulique).
  const Champ_Inc_base& vit = vitesse_transportante();
  if (sub_type(Champ_Face_PolyMAC_MPFA, vit))
    {
      Champ_Face_PolyMAC_MPFA& vit_m =
        ref_cast_non_const(Champ_Face_PolyMAC_MPFA, vit);
      vit_m.init_auxiliary_variables();
      // update_ve() gates on the MD_Vector of the *current* temporal case only;
      // drive it over every case so that passe()/futur() are all populated.
      for (int n = 0; n < vit_m.nb_valeurs_temporelles(); n++)
        vit_m.update_ve(vit_m.futur(n));
    }
  vitesse_aux_preparees_ = true;
}

/*! @brief Builds the kernel velocity gradient field `gradient_vitesse`
 *         (Discret_Thyd::grad_u) once.
 */
void Convection_Diffusion_Magnetic_field::construire_gradient_vitesse() const
{
  if (gradient_vitesse_)
    return;
  preparer_vitesse_aux_elems();
  const Discret_Thyd& dis = ref_cast(Discret_Thyd, discretisation());
  dis.grad_u(domaine_dis(), domaine_Cl_dis(), vitesse_transportante(), gradient_vitesse_);
  gradient_vitesse_->mettre_a_jour(schema_temps().temps_init());
}

/*! @brief Fills `u_elem` (nb_elem x dim) with the velocity at the elements. */
void Convection_Diffusion_Magnetic_field::vitesse_aux_elements(DoubleTab& u_elem) const
{
  preparer_vitesse_aux_elems();

  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne = dvf.nb_elem();
  u_elem.resize(ne, dimension);
  IntVect polys(ne);
  for (int e = 0; e < ne; e++)
    polys(e) = e;
  // dvf.xp(): centre de gravite des elements (positionnement des valeurs).
  // The effective transport velocity (base vitesse_transportante()): the
  // data placeholder in standalone mode, the Navier-Stokes unknown in the
  // two-way mode — never the raw placeholder member.
  vitesse_transportante().valeur_aux_elems(dvf.xp(), polys, u_elem);
}

/*! @brief Re-extracts the element block of `gradient_vitesse` into
 *         `g` (nb_elem x dim*dim), row-major g(e, i*dim+j) = du_i/dx_j.
 *
 *  The kernel field stores the element gradient at row nb_faces_tot + e*dim+j,
 *  column i (i.e. the transpose of the natural per-element layout, as
 *  documented in docs/content/dev_corner/kernel_reuse.md "Getting a velocity gradient for
 *  free", used by Terme_Source_Induction_stretching).
 */
void Convection_Diffusion_Magnetic_field::gradient_vitesse_elements(DoubleTab& g) const
{
  construire_gradient_vitesse();

  const DoubleTab& gu = gradient_vitesse_->valeurs();
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne = dvf.nb_elem(), nf_tot = dvf.nb_faces_tot(), dim = Objet_U::dimension;
  g.resize(ne, dim * dim);
  // The kernel element gradient sits at row nf_tot + e*dim + j, column i
  // (transpose of the natural layout); re-extract as g(e, i*dim+j) = du_i/dx_j.
  for (int e = 0; e < ne; e++)
    for (int i = 0; i < dim; i++)
      for (int j = 0; j < dim; j++)
        g(e, i * dim + j) = gu(nf_tot + e * dim + j, i);
}


/*! @brief Green-Gauss element gradient of the magnetic unknown.
 *
 *  Two passes:
 *  - Pass 1 fills the standard Green-Gauss gradient for every element (local
 *    and ghost), taking the element's own value at boundary faces (zero
 *    normal gradient, consistent with the module's Neumann-like wall CLs);
 *  - Pass 2 replaces the gradient of wall-adjacent cells by that of a nearby
 *    interior cell found by BFS (the B2 correction), which is exact for
 *    linear fields and O(h) otherwise — Pass 1 alone is O(h) wrong at
 *    boundary cells.
 *
 *  @param[out] gb the gradient table, resized to
 *                 (nb_elem_tot, nb_composantes * dimension), row-major
 *                 gb(e, c*dim + d) = d b_c / d x_d.  Covers ALL elements so
 *                 parallel consumers may index up to nb_elem_tot().
 */
void Convection_Diffusion_Magnetic_field::gradient_b_elements(DoubleTab& gb) const
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const DoubleTab& b = couplage_fort() ? inconnue().futur() : inconnue().valeurs();
  // gb covers ALL elements, local and ghost: parallel consumers (the Lorentz
  // source) evaluate per-element data on ghost elements through joint faces,
  // so ghost rows must be filled with valid data, never read out of bounds.
  const int ne_tot = dvf.nb_elem_tot(), ne = dvf.nb_elem();
  const int nb_b = nb_composantes(), dim = Objet_U::dimension;
  gb.resize(ne_tot, nb_b * dim);
  gb = 0.;

  const IntTab& face_voisins = dvf.face_voisins();
  const IntTab& elem_faces = dvf.elem_faces();
  const DoubleTab& face_normales = dvf.face_normales();
  const DoubleVect& volumes = dvf.volumes();
  const int nfe = elem_faces.dimension(1);

  // Identify conducting-wall faces (Paroi_conductrice_magnetique) so that Pass 1
  // can use 0 for the tangential components (Dirichlet) and the cell value for
  // the normal component (Neumann), instead of the default zero normal
  // gradient on every component.
  std::vector<char> is_cond_face(dvf.nb_faces_tot(), 0);
  {
    const Domaine_Cl_dis_base& dom_cl = domaine_Cl_dis();
    for (int icl = 0; icl < dom_cl.nb_cond_lim(); icl++)
      {
        const Cond_lim_base& cl = dom_cl.les_conditions_limites(icl).valeur();
        if (sub_type(Paroi_conductrice_magnetique, cl))
          {
            const Front_VF& fvf = ref_cast(Front_VF, cl.frontiere_dis());
            for (int k = 0; k < fvf.nb_faces_tot(); k++)
              is_cond_face[fvf.num_face(k)] = 1;
          }
      }
  }

  // Identify Dirichlet (magnetic_field_impose) boundary faces so Pass 1 uses
  // the prescribed value as the boundary trace (non-homogeneous Dirichlet),
  // instead of the adjacent cell value (Neumann).
  std::vector<char> is_dirichlet_face(dvf.nb_faces_tot(), 0);
  std::vector<double> dirichlet_value((size_t)dvf.nb_faces_tot() * nb_b, 0.);
  {
    const Domaine_Cl_dis_base& dom_cl = domaine_Cl_dis();
    for (int icl = 0; icl < dom_cl.nb_cond_lim(); icl++)
      {
        const Cond_lim_base& cl = dom_cl.les_conditions_limites(icl).valeur();
        if (!sub_type(Dirichlet, cl))
          continue;
        const Dirichlet& dir = ref_cast(Dirichlet, cl);
        const Front_VF& fvf = ref_cast(Front_VF, cl.frontiere_dis());
        const DoubleTab& vals = dir.tab_val_imp(inconnue().temps());
        for (int k = 0; k < fvf.nb_faces_tot(); k++)
          {
            const int f = fvf.num_face(k);
            if (f < 0 || f >= (int)is_dirichlet_face.size()) continue;
            is_dirichlet_face[f] = 1;
            for (int c = 0; c < nb_b && c < dim; c++)
              dirichlet_value[f * nb_b + c] = vals(k, c);
          }
      }
  }

  // Pass 1 — standard Green-Gauss
  // element-wise from elem_faces(): valid for every element up to ne_tot in
  // parallel, the same pattern as the kernel PolyMAC field operators.
  // Boundary faces take the element's own value (zero normal gradient), except
  // on conducting walls where tangential components use 0 (Dirichlet).
  for (int e = 0; e < ne_tot; e++)
    {
      const double inv_ve = 1. / volumes(e);
      for (int j = 0; j < nfe; j++)
        {
          const int f = elem_faces(e, j);
          if (f < 0)
            continue;
          // Orientation: the face normal points out of face_voisins(f, 0).
          const bool is_e0 = (face_voisins(f, 0) == e);
          const int e_other = is_e0 ? face_voisins(f, 1) : face_voisins(f, 0);
          const double sgn = is_e0 ? 1. : -1.;
          const bool cond = (e_other < 0) && (f < (int)is_cond_face.size()) && is_cond_face[f];
          // Perfect conductor (b x n = 0): tangential components are zero and
          // the normal component is free (Neumann).  Project b_cell onto the
          // unit normal so b_boundary = (b_cell . n_hat) * n_hat, which is
          // exact for axis-aligned walls and accurate for general (curved)
          // walls — unlike the previous dominant-component approximation.
          double n2 = 0.;
          double bn = 0.;
          if (cond && nb_b == dim)
            {
              for (int d = 0; d < dim; d++)
                {
                  const double nd = face_normales(f, d);
                  n2 += nd * nd;
                  bn += b(e, d) * nd;
                }
              if (n2 > 0.)
                bn /= n2; // bn = (b . n) / |n|^2, so bf_c = bn * n_c = (b.n_hat)*n_hat_c
              else
                bn = 0.;
            }
          for (int c = 0; c < nb_b; c++)
            {
              double bf;
              if (e_other >= 0)
                bf = 0.5 * (b(e, c) + b(e_other, c));
              else if (is_dirichlet_face[f])
                bf = dirichlet_value[f * nb_b + c]; // prescribed non-homogeneous Dirichlet
              else if (cond && nb_b == dim && n2 > 0.)
                bf = bn * face_normales(f, c); // b_parallel = (b.n/|n|^2) * n
              else if (cond)
                bf = 0.; // scalar model: all components tangential
              else
                bf = b(e, c); // default zero normal gradient
              for (int d = 0; d < dim; d++)
                gb(e, c * dim + d) += sgn * bf * face_normales(f, d) * inv_ve;
            }
        }
    }

  // Pass 2 — boundary-cell correction (B2): replace the full gradient tensor
  // of boundary cells by the gradient of an interior neighbour, which for a
  // linear field is exact and O(h) for general nonlinear fields.  This gives
  // exact (linear-field) divergence at the two wall-adjacent cells, where
  // Pass 1 would have O(h) error.
  // Determine boundary/interior status based on cell adjacency to wall faces.
  // Local faces only: ghost elements are never wall-adjacent, and keeping the
  // neighbour search inside this rank's local cells makes it deterministic.
  const int nb_faces = dvf.nb_faces();
  std::vector<int> is_boundary(ne, 0);
  // Conducting/Dirichlet walls: Pass 1 already applies the correct BC trace;
  // copying an interior gradient (Pass 2) would overwrite it and degrade
  // tangential/normal accuracy on non-axis-aligned walls.
  std::vector<char> skip_b2(ne, 0);
  for (int f = 0; f < nb_faces; f++)
    {
      const int e0 = face_voisins(f, 0), e1 = face_voisins(f, 1);
      if (e0 >= 0 && e0 < ne && e1 < 0)
        is_boundary[e0] = 1;
      if (e1 >= 0 && e1 < ne && e0 < 0)
        is_boundary[e1] = 1;
      const bool special = ((f < (int)is_cond_face.size() && is_cond_face[f])
                            || (f < (int)is_dirichlet_face.size() && is_dirichlet_face[f]));
      if (special)
        {
          if (e0 >= 0 && e0 < ne && e1 < 0)
            skip_b2[e0] = 1;
          if (e1 >= 0 && e1 < ne && e0 < 0)
            skip_b2[e1] = 1;
        }
    }

  // Build adjacency list for boundary cells.
  std::vector<std::vector<int>> adj(ne);
  for (int f = 0; f < nb_faces; f++)
    {
      const int e0 = face_voisins(f, 0), e1 = face_voisins(f, 1);
      if (e0 < 0 || e0 >= ne || e1 < 0 || e1 >= ne)
        continue;
      adj[e0].push_back(e1);
      adj[e1].push_back(e0);
    }

  // Find reference interior neighbour via BFS (depth cap 3) for each boundary cell.
  std::vector<int> ref(ne, -1);
  for (int e = 0; e < ne; e++)
    {
      if (!is_boundary[e])
        continue;
      // BFS outward to first fully-interior cell.
      std::vector<char> seen(ne, 0);
      seen[e] = 1;
      std::vector<int> frontier = {e};
      for (int depth = 0; depth < 3 && ref[e] < 0; depth++)
        {
          std::vector<int> nxt;
          for (int cur : frontier)
            {
              for (int n : adj[cur])
                {
                  if (seen[n])
                    continue;
                  seen[n] = 1;
                  nxt.push_back(n);
                  if (!is_boundary[n])
                    { ref[e] = n; break; }
                }
              if (ref[e] >= 0)
                break;
            }
          frontier = nxt;
        }
      // Fallback: nearest-adject neighbor.
      if (ref[e] < 0)
        for (int n : adj[e])
          { if (is_boundary[n] == 0) { ref[e] = n; break; } }
      if (ref[e] < 0)
        if (adj[e].size() > 0)
          ref[e] = adj[e][0];
    }

  // Apply correction: copy full tensor from interior reference (only if has ref).
  for (int e = 0; e < ne; e++)
    {
      if (ref[e] < 0 || skip_b2[e])
        continue;
      const int r = ref[e];
      for (int k = 0; k < nb_b * dim; k++)
        gb(e, k) = gb(r, k);
    }
}

/*! @brief Per-step Hodge projection of b (cleans valeurs()). */
void Convection_Diffusion_Magnetic_field::mettre_a_jour(double temps)
{
  Convection_Diffusion_Temperature_base::mettre_a_jour(temps);

  // Refresh the molecular magnetic diffusivity eta when it is a derived field
  // (e.g. a temperature-dependent Champ_Fonc_Fonction / Champ_Fonc_Tabule).
  // The diffusion operator holds a reference to the same field and sees the
  // new values.
  if (diffusivite_magnetique_)
    diffusivite_magnetique_->mettre_a_jour(temps);
  if (diffusivite_effective_)
    {
      diffusivite_effective_->mettre_a_jour(temps);
    }

  if (!correction_divergence_)
    return;
  correction_count_++;
  if (correction_count_ % frequence_correction() != 0)
    return;
  build_bc_trace_tables(temps);
  DoubleTab& b = inconnue().valeurs();
  corriger_divergence(b);
  b.echange_espace_virtuel();
}

/*! @brief Initial cleaning of a non-solenoidal Champ_Init. */
int Convection_Diffusion_Magnetic_field::preparer_calcul()
{
  if (correction_divergence_ && !solveur_divergence_lu_)
    Process::exit("Convection_Diffusion_Magnetic_field: the correction_divergence block "
                  "requires a solveur_divergence (e.g. solveur_divergence Petsc Gmres { precond diag { } }).");
  int ret = Convection_Diffusion_Temperature_base::preparer_calcul();
  if (correction_divergence_)
    {
      build_bc_trace_tables(inconnue().temps());
      DoubleTab& b = inconnue().valeurs();
      corriger_divergence(b);
      b.echange_espace_virtuel();
    }
  return ret;
}

/*! @brief Builds the L = D . D^T matrix once (cached). */
void Convection_Diffusion_Magnetic_field::assembler_correction()
{
  if (!bc_trace_built_)
    build_bc_trace_tables(inconnue().temps());
  if (L_assembled_)
    return;
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne = dvf.nb_elem(), ne_tot = dvf.nb_elem_tot();
  const int dim = Objet_U::dimension, nfe = dvf.elem_faces().dimension(1);
  const IntTab& face_voisins = dvf.face_voisins();
  const IntTab& elem_faces = dvf.elem_faces();
  const DoubleTab& face_normales = dvf.face_normales();
  const DoubleVect& volumes = dvf.volumes();

  // Flatten connectivity into plain vectors (kernel convention).
  const int nf = dvf.nb_faces_tot();
  std::vector<int> fv_flat((size_t)nf * 2);
  for (int f = 0; f < nf; f++) { fv_flat[f*2+0] = face_voisins(f, 0); fv_flat[f*2+1] = face_voisins(f, 1); }
  std::vector<double> fn_flat((size_t)nf * dim);
  for (int f = 0; f < nf; f++)
    for (int d = 0; d < dim; d++) fn_flat[f*dim+d] = face_normales(f, d);
  std::vector<double> vol_all(ne_tot);
  for (int e = 0; e < ne_tot; e++) vol_all[e] = volumes(e);
  std::vector<int> ef_all((size_t)ne_tot * nfe);
  for (int e = 0; e < ne_tot; e++)
    for (int j = 0; j < nfe; j++) ef_all[e*nfe+j] = elem_faces(e, j);

  std::vector<double> L_flat;
  const bool matricielle = (methode_correction_ == "matricielle_petsc");
  if (matricielle)
    {
      // Band-limited sparse assembly: L(e,r) = sum_dof rows[e](dof).rows[r](dof).
      // The nonzero pattern of row e only spans the columns of rows[e], so the
      // dense ne x ne_tot table of the a_posteriori path is never materialized.
      // The accumulation order matches assemble_L, so shared entries are
      // bit-identical to the dense path.
      const int nb_dofs = ne_tot * nb_composantes();
      Correction_Divergence_kernel::DivergenceRows rows;
      Correction_Divergence_kernel::assemble_divergence_rows(
        ne_tot, nb_composantes(), dim, nfe, vol_all, fv_flat, ef_all, fn_flat, rows,
        bc_trace_type_, bc_trace_value_);
      std::vector<Correction_Divergence_kernel::DivergenceRow> columns;
      Correction_Divergence_kernel::transpose_columns(rows, nb_dofs, columns);

      std::vector<std::map<int, double>> entries(ne);
      for (int e = 0; e < ne; e++)
        for (const auto& [dof, coeff_e] : rows[e])
          for (const auto& [r, coeff_r] : columns[dof])
            entries[e][r] += coeff_e * coeff_r;

      Stencil stencil(0, 2);
      for (int e = 0; e < ne; e++)
        {
          stencil.append_line(e, e);
          for (const auto& [r, value] : entries[e])
            if (value != 0.)
              stencil.append_line(e, r);
        }
      tableau_trier_retirer_doublons(stencil);
      Matrix_tools::allocate_morse_matrix(ne, ne_tot, stencil, L_matrix_);
      L_matrix_.sort_stencil();
      for (int e = 0; e < ne; e++)
        for (const auto& [r, value] : entries[e])
          if (value != 0.)
            L_matrix_(e, r) = value;

      // Declare the constant mode as a candidate nullspace on the matrix:
      // Solv_Petsc applies MatSetNullSpace/MatSetNearNullSpace and verifies it
      // with MatNullSpaceTest (kernel warning fallback if the mode is not
      // actually null).  For this operator the exact null mode of L = D D^T is
      // the checkerboard parity field (unit test
      // UniformGramHasParityNullModeNotConstantNullMode), and every null mode
      // lies in null(D^T), so it is invisible to the corrected field; the
      // right-hand side D b is orthogonal to it by construction.  The
      // +1e-12 shift of the a_posteriori path therefore regularizes a
      // direction that never changes b — it is dropped here without bias.
      L_matrix_.set_has_constant_nullspace(true);
      Cerr << "correction_divergence: methode matricielle_petsc - L assembled sparse "
           << "(nnz = " << L_matrix_.nb_coeff() << "), nullspace declaration handed to "
           << "PETSc for verification, no diagonal regularization." << finl;
    }
  else
    {
      Correction_Divergence_kernel::assemble_L(ne, ne_tot, nb_composantes(), dim, nfe,
                                               vol_all, fv_flat, ef_all, fn_flat, nf, L_flat, bc_trace_type_);

      // Fill the Matrice_Morse from the flat coefficients.
      // Build the stencil from nonzero entries.
      Stencil stencil(0, 2);
      for (int e = 0; e < ne; e++)
        {
          // Preserve diagonal entries in the sparse pattern for regularization.
          stencil.append_line(e, e);
          for (int eb = 0; eb < ne_tot; eb++)
            if (L_flat[e * ne_tot + eb] != 0.)
              stencil.append_line(e, eb);
        }
      tableau_trier_retirer_doublons(stencil);
      Matrix_tools::allocate_morse_matrix(ne, ne_tot, stencil, L_matrix_);
      L_matrix_.sort_stencil();
      for (int e = 0; e < ne; e++)
        for (int eb = 0; eb < ne_tot; eb++)
          if (L_flat[e * ne_tot + eb] != 0.)
            L_matrix_(e, eb) = L_flat[e * ne_tot + eb];

      // The cell-centred divergence can have redundant rows (e.g. on symmetric
      // meshes). A tiny diagonal shift regularizes those null modes without
      // materially changing the projected divergence.
      double max_diagonal = 0.;
      for (int e = 0; e < ne; e++) max_diagonal = std::max(max_diagonal, std::fabs(L_matrix_(e, e)));
      const double regularization = 1.e-12 * max_diagonal;
      for (int e = 0; e < ne; e++) L_matrix_(e, e) += regularization;
    }
  L_assembled_ = true;
}

/*! @brief Rebuilds bc_trace_type_/bc_trace_value_ from the CLs. */
void Convection_Diffusion_Magnetic_field::build_bc_trace_tables(double temps)
{
  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int nf_tot = dvf.nb_faces_tot();
  const int dim = Objet_U::dimension;
  bc_trace_type_.assign(nf_tot, 0); // BC_NEUMANN default
  bc_trace_value_.assign((size_t)nf_tot * dim, 0.);
  const Domaine_Cl_dis_base& dom_cl = domaine_Cl_dis();
  for (int icl = 0; icl < dom_cl.nb_cond_lim(); icl++)
    {
      const Cond_lim_base& cl = dom_cl.les_conditions_limites(icl).valeur();
      if (!sub_type(Dirichlet, cl))
        continue;
      const Dirichlet& dir = ref_cast(Dirichlet, cl);
      const Front_VF& fvf = ref_cast(Front_VF, cl.frontiere_dis());
      const DoubleTab& vals = dir.tab_val_imp(temps);
      for (int k = 0; k < fvf.nb_faces_tot(); k++)
        {
          const int f = fvf.num_face(k);
          if (f < 0 || f >= nf_tot) continue;
          bc_trace_type_[f] = 1; // BC_DIRICHLET
          for (int d = 0; d < dim; d++)
            bc_trace_value_[f * dim + d] = vals(k, d);
        }
    }
  bc_trace_built_ = true;
}

/*! @brief Projects b in place: b <- b - D^T phi, with L phi = D b. */
void Convection_Diffusion_Magnetic_field::corriger_divergence(DoubleTab& b)
{
  if (!correction_divergence_)
    return;
  build_bc_trace_tables(inconnue().temps());
  if (!L_assembled_)
    assembler_correction();

  const Domaine_VF& dvf = ref_cast(Domaine_VF, domaine_dis());
  const int ne = dvf.nb_elem(), ne_tot = dvf.nb_elem_tot();
  const int dim = Objet_U::dimension, nfe = dvf.elem_faces().dimension(1);
  const IntTab& face_voisins = dvf.face_voisins();
  const IntTab& elem_faces = dvf.elem_faces();
  const DoubleTab& face_normales = dvf.face_normales();
  const DoubleVect& volumes = dvf.volumes();

  const int nf = dvf.nb_faces_tot();
  const int nf_real = dvf.nb_faces();
  std::vector<int> fv_flat((size_t)nf * 2);
  for (int f = 0; f < nf; f++) { fv_flat[f*2+0] = face_voisins(f, 0); fv_flat[f*2+1] = face_voisins(f, 1); }
  std::vector<double> fn_flat((size_t)nf * dim);
  for (int f = 0; f < nf; f++)
    for (int d = 0; d < dim; d++) fn_flat[f*dim+d] = face_normales(f, d);
  // Flatten b into a plain vector (ne_tot * nb_composantes) for D.
  const int nb_b = nb_composantes();
  std::vector<double> b_flat((size_t)ne_tot * nb_b);
  for (int e = 0; e < ne_tot; e++)
    for (int c = 0; c < nb_b; c++) b_flat[e*nb_b+c] = b(e, c);

  double flux_scale = 0.;
  const double local_net_flux = Correction_Divergence_kernel::net_boundary_flux(
                                  ne_tot, nb_b, dim, fv_flat, fn_flat, nf_real, b_flat, flux_scale,
                                  bc_trace_type_, bc_trace_value_);
  const double net_flux = Process::mp_sum(local_net_flux);
  flux_scale = Process::mp_sum(flux_scale);
  if (!Correction_Divergence_kernel::compatible_net_flux(net_flux, flux_scale))
    {
      Cerr << "correction_divergence: Gauss law violated by boundary conditions; "
           << "net prescribed magnetic flux = " << net_flux << finl;
      Process::exit();
    }

  // volumes/elems for all elements
  std::vector<double> vol_all2(ne_tot);
  for (int e = 0; e < ne_tot; e++) vol_all2[e] = volumes(e);
  std::vector<int> ef_all2((size_t)ne_tot * nfe);
  for (int e = 0; e < ne_tot; e++)
    for (int j = 0; j < nfe; j++) ef_all2[e*nfe+j] = elem_faces(e, j);

  std::vector<double> rhs(ne, 0.);
  Correction_Divergence_kernel::divergence_pass1(ne, ne_tot, nb_b, dim, nfe, vol_all2, fv_flat, ef_all2, fn_flat, nf, b_flat, rhs,
                                                 bc_trace_type_, bc_trace_value_);
  // Remove the (volume-weighted) mean: a small discrete net-flux imbalance on
  // coarse/curved closed meshes would otherwise make the Neumann Poisson system
  // incompatible and the Krylov solve diverge.
  double sum_rhs_v = 0., sum_v = 0.;
  for (int e = 0; e < ne; e++) { sum_rhs_v += rhs[e] * vol_all2[e]; sum_v += vol_all2[e]; }
  sum_rhs_v = Process::mp_sum(sum_rhs_v);
  sum_v = Process::mp_sum(sum_v);
  const double rhs_mean = (sum_v > 0.) ? sum_rhs_v / sum_v : 0.;
  for (int e = 0; e < ne; e++) rhs[e] -= rhs_mean;
  // rhs(e) *= V_e? D already divides by V_e. Convert to a DoubleVect aligned with the matrix (rows = elements).
  DoubleVect secmem;
  MD_Vector_tools::creer_tableau_distribue(inconnue().valeurs().get_md_vector(), secmem);
  for (int e = 0; e < ne; e++) secmem(e) = rhs[e];

  const bool matricielle = (methode_correction_ == "matricielle_petsc");
  DoubleVect phi;
  MD_Vector_tools::creer_tableau_distribue(inconnue().valeurs().get_md_vector(), phi);
  if (matricielle && phi_prec_prete_)
    phi = phi_prec_;   // warm start: the previous potential is a good initial guess.
  else
    phi = 0.;
  solveur_divergence_.resoudre_systeme(L_matrix_, secmem, phi);
  phi.echange_espace_virtuel();
  if (matricielle)
    {
      phi_prec_ = phi;
      phi_prec_prete_ = true;
    }

  // Re-build connectivity for ALL elements (ghosts included) for D^T.
  std::vector<int> ef_all((size_t)ne_tot * nfe);
  for (int e = 0; e < ne_tot; e++)
    for (int j = 0; j < nfe; j++) ef_all[e*nfe+j] = elem_faces(e, j);
  std::vector<double> vol_all(ne_tot);
  for (int e = 0; e < ne_tot; e++) vol_all[e] = volumes(e);

  // D^T phi -> correction of the owned magnetic field cells.
  std::vector<double> phi_flat(ne_tot, 0.);
  for (int e = 0; e < ne_tot; e++) phi_flat[e] = phi(e);
  std::vector<double> g_flat((size_t)ne_tot * nb_b, 0.);
  Correction_Divergence_kernel::divergence_transpose(ne, ne_tot, nb_b, dim, nfe,
                                                     vol_all, fv_flat, ef_all, fn_flat,
                                                     nf, phi_flat, g_flat, bc_trace_type_, bc_trace_value_);

  // Apply correction: b <- b - D^T phi (local elements, matching components).
  for (int e = 0; e < ne; e++)
    for (int c = 0; c < nb_b && c < dim; c++)
      b(e, c) -= g_flat[e * nb_b + c];

  b.echange_espace_virtuel();

  // Watchdog.  In matricielle_petsc mode the post-correction maximum is also
  // printed every step (div(B) time history for the comparison form), with a
  // global maximum so the metric is rank-complete in parallel.
  if (seuil_divergence_ > 0. || matricielle)
    {
      std::vector<double> div_after(ne);
      std::vector<double> bflat2((size_t)ne_tot * nb_b);
      for (int e = 0; e < ne_tot; e++)
        for (int c = 0; c < nb_b; c++)
          bflat2[e*nb_b+c] = b(e, c);
      Correction_Divergence_kernel::divergence_pass1(ne, ne_tot, nb_b, dim, nfe, vol_all, fv_flat, ef_all, fn_flat, nf, bflat2, div_after,
                                                     bc_trace_type_, bc_trace_value_);
      double mx = 0.;
      for (int e = 0; e < ne; e++)
        if (std::fabs(div_after[e]) > mx) mx = std::fabs(div_after[e]);
      if (matricielle)
        {
          const double mx_global = Process::mp_max(mx);
          Cout << "corr_divB: max|div apres correction| = " << mx_global << finl;
        }
      if (seuil_divergence_ > 0. && mx > seuil_divergence_)
        {
          Cerr << "correction_divergence: post-correction divergence " << mx
               << " exceeds seuil " << seuil_divergence_ << finl;
          Process::exit();
        }
    }
}
