/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * Installs the facilities layer on the nodes of a run (docs/designs/etsi-facilities.md).
 * Stage S0: the class exists so ITS.cc and the module link; it installs nothing yet.
 */
#ifndef FACILITIES_HELPER_H
#define FACILITIES_HELPER_H

#include <ns3/node-container.h>

#include <stdint.h>

namespace ns3 {

class FacilitiesHelper
{
public:
  FacilitiesHelper ();

  /** First stream index of the module's random variables (--FacStreamBase) */
  void SetStreamBase (int64_t base);
  int64_t GetStreamBase (void) const;

  /** Installs the per-node stacks. S0: no-op, returns the number of nodes it would serve */
  uint32_t Install (NodeContainer nodes);

private:
  int64_t m_streamBase;
};

} // namespace ns3

#endif // FACILITIES_HELPER_H
