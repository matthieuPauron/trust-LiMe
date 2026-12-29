/****************************************************************************
 * trust-LiMe — steady electric-potential equation (DC conduction / EM pump).
 *
 *     J = sigma * (-grad(phi) + u x B),      div(J) = 0.
 ****************************************************************************/
#ifndef Equation_potentiel_electrique_included
#define Equation_potentiel_electrique_included

#include <Equation_base.h>
#include <Champ_Inc_base.h>
#include <Champ_Don_base.h>
#include <Champ_Fonc_base.h>
#include <Matrice_Morse.h>
#include <SolveurSys.h>
#include <TRUST_Ref.h>
#include <Operateur.h>
#include <vector>

class Navier_Stokes_std;

/*! @brief Steady electric-potential equation: -div(sigma grad phi) = div(sigma u x B). */
class Equation_potentiel_electrique : public Equation_base
{
  Declare_instanciable(Equation_potentiel_electrique);

public:
  void set_param(Param& param) const;
  int lire_motcle_non_standard(const Motcle& mot, Entree& is) override;
  void associer_milieu_base(const Milieu_base&) override;
  const Milieu_base& milieu() const override;
  Milieu_base& milieu() override;
  int nombre_d_operateurs() const override;
  const Operateur& operateur(int) const override;
  Operateur& operateur(int) override;
  const Champ_Inc_base& inconnue() const override;
  Champ_Inc_base& inconnue() override;
  void discretiser() override;
  void completer() override;
  int preparer_calcul() override;
  void mettre_a_jour(double temps) override;
  const Motcle& domaine_application() const override;
  DoubleTab& derivee_en_temps_inco(DoubleTab&) override;
  int equation_non_resolue() const override { return 1; }

  const Champ_Don_base& champ_sigma() const;
  const std::vector<double>& last_face_currents() const { return last_face_current_; }
  const std::vector<int>& last_bc_type() const { return bc_type_; }
  const std::vector<double>& last_bc_value() const { return bc_value_; }
  const std::vector<double>& last_tau() const { return tau_face_; }
  const std::vector<double>& last_emf_flux() const { return emf_flux_; }
  const std::vector<double>& last_sigma_cell() const { return sigma_cell_; }
  const std::vector<double>& last_phi() const { return phi_cell_; }
  const std::vector<double>& last_j_cell() const { return j_cell_; }
  const std::vector<double>& last_q_joule() const { return q_joule_cell_; }
  bool has_solution() const { return solution_ready_; }

  // Imposed B used by the ohmic solve (uniform for now); returns false if none.
  bool get_B_impose(double B[3]) const;

  void creer_champ(const Motcle& motlu) override;
  bool has_champ(const Motcle& nom, OBS_PTR(Champ_base)& ref_champ) const override;
  bool has_champ(const Motcle& nom) const override;
  const Champ_base& get_champ(const Motcle& nom) const override;
  void get_noms_champs_postraitables(Noms& nom, Option opt = NONE) const override;

  void resoudre_potentiel();

private:
  void build_bc_tables();
  void fill_sigma_cells(std::vector<double>& sigma_cell) const;
  void fill_emf_cells(std::vector<double>& emf_cell) const;
  const Navier_Stokes_std* eq_navier_stokes() const;
  void update_post_fields();

  OWN_PTR(Champ_Inc_base) le_potentiel_;
  OWN_PTR(Champ_Don_base) sigma_;
  OWN_PTR(Champ_Don_base) vitesse_imposee_;
  OWN_PTR(Champ_Don_base) champ_B_;
  double B_impose_[3] = {0., 0., 0.};
  bool B_impose_set_ = false;
  bool vitesse_hydraulique_ = false;
  mutable OBS_PTR(Navier_Stokes_std) eq_ns_;

  SolveurSys solveur_sys_;
  Matrice_Morse matrice_;
  bool matrice_assembled_ = false;
  bool solution_ready_ = false;

  std::vector<int> bc_type_;
  std::vector<double> bc_value_;
  std::vector<double> tau_face_;
  std::vector<double> emf_flux_;
  std::vector<double> last_face_current_;
  std::vector<double> sigma_cell_;
  std::vector<double> phi_cell_;
  std::vector<double> j_cell_;
  std::vector<double> q_joule_cell_;
  std::vector<double> last_emf_cell_;

  OWN_PTR(Champ_Fonc_base) ch_courant_ohmique_;
  OWN_PTR(Champ_Fonc_base) ch_puissance_joule_;

  OBS_PTR(Milieu_base) le_milieu_;
};

#endif
