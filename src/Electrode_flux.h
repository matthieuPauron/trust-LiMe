#ifndef Electrode_flux_included
#define Electrode_flux_included
#include <Dirichlet.h>
/*! @brief Electrode with imposed normal current density J.n (A/m2).
 *  Inherits Dirichlet for value storage; interpreted as flux BC by Equation_potentiel_electrique.
 */
class Electrode_flux : public Dirichlet
{
  Declare_instanciable(Electrode_flux);
};
#endif
