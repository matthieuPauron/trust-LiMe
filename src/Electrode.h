#ifndef Electrode_included
#define Electrode_included
#include <Dirichlet.h>
/*! @brief Electrode with imposed potential (phi = V). */
class Electrode : public Dirichlet
{
  Declare_instanciable(Electrode);
};
#endif
