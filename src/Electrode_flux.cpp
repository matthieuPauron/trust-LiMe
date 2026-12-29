#include <Electrode_flux.h>
#include <Motcle.h>
Implemente_instanciable(Electrode_flux, "electrode_flux", Dirichlet);
// XD electrode_flux Dirichlet electrode_flux 0 Electrode with imposed normal current density J.n (A/m2).
// XD attr front_field_base front_field_base front_field_base 1 Imposed normal current density (A/m2, outward from fluid).
Sortie& Electrode_flux::printOn(Sortie& s) const { return s << que_suis_je() << finl; }
Entree& Electrode_flux::readOn(Entree& s)
{
  if (app_domains.size() == 0) app_domains = {Motcle("Electrique"), Motcle("Thermique"), Motcle("indetermine")};
  return Dirichlet::readOn(s);
}
