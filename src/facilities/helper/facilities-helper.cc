/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */

#include "facilities-helper.h"

namespace ns3 {

FacilitiesHelper::FacilitiesHelper () : m_streamBase (100000)
{
}

void
FacilitiesHelper::SetStreamBase (int64_t base)
{
  m_streamBase = base;
}

int64_t
FacilitiesHelper::GetStreamBase (void) const
{
  return m_streamBase;
}

uint32_t
FacilitiesHelper::Install (NodeContainer nodes)
{
  return nodes.GetN ();
}

} // namespace ns3
