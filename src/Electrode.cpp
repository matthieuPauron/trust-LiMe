#include <Electrode.h>
#include <Motcle.h>
Implemente_instanciable(Electrode, "electrode", Dirichlet);
// XD electrode Dirichlet electrode 0 Imposed-potential electrode for Equation_potentiel_electrique.
// XD attr front_field_base front_field_base front_field_base 1 Imposed electric potential (V).
Sortie& Electrode::printOn(Sortie& s) const { return s << que_suis_je() << finl; }
Entree& Electrode::readOn(Entree& s)
{
  if (app_domains.size() == 0) app_domains = {Motcle("Electrique"), Motcle("Thermique"), Motcle("indetermine")};
  return Dirichlet::readOn(s);
}
