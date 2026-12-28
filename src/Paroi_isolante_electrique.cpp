#include <Paroi_isolante_electrique.h>
#include <Motcle.h>
Implemente_instanciable(Paroi_isolante_electrique, "paroi_isolante_electrique", Neumann_paroi_adiabatique);
// XD paroi_isolante_electrique Neumann_paroi_adiabatique paroi_isolante_electrique 0 Electrically insulating wall (J.n = 0).
Sortie& Paroi_isolante_electrique::printOn(Sortie& s) const { return s << que_suis_je() << finl; }
Entree& Paroi_isolante_electrique::readOn(Entree& s)
{
  if (app_domains.size() == 0) app_domains = {Motcle("Electrique"), Motcle("Thermique"), Motcle("indetermine")};
  return Neumann_paroi_adiabatique::readOn(s);
}
