#ifndef Terme_Source_Joule_included
#define Terme_Source_Joule_included

#include <Source_base.h>
#include <TRUST_Ref.h>

class Equation_potentiel_electrique;

/*! @brief Volumetric Joule heating q = |J|^2/sigma (W/m^3) added to the
 *  thermal equation.  J is taken from the solved Equation_potentiel_electrique.
 */
class Terme_Source_Joule : public Source_base
{
  Declare_instanciable_sans_constructeur(Terme_Source_Joule);
public:
  Terme_Source_Joule();
  int has_interface_blocs() const override { return 1; }
  void dimensionner_blocs(matrices_t matrices, const tabs_t& semi_impl = {}) const override { }
  void ajouter_blocs(matrices_t matrices, DoubleTab& secmem, const tabs_t& semi_impl = {}) const override;
  void associer_pb(const Probleme_base&) override;
  void mettre_a_jour(double temps) override { }
  void check_multiphase_compatibility() const override { }

protected:
  OBS_PTR(Equation_potentiel_electrique) eq_phi_;
  void associer_domaines(const Domaine_dis_base&, const Domaine_Cl_dis_base&) override { }
};

#endif
