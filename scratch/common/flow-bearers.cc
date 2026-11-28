#include "flow-bearers.h"

#include <ns3/applications-module.h>
#include <ns3/boolean.h>
#include <ns3/internet-module.h>
#include <ns3/nist-lte-prose-helper.h>
#include <ns3/nist-lte-radio-bearer-info.h>
#include <ns3/nist-lte-rlc.h>
#include <ns3/nist-lte-ue-rrc.h>
#include <ns3/nist-sl-tft.h>
#include <ns3/nr-v2x-ue-mac.h>
#include <ns3/nr-v2x-ue-net-device.h>
#include <ns3/pointer.h>
#include <ns3/simulator.h>

#include <sstream>

namespace ns3 {
namespace flowbearers {

Bearer
MakeBearer (uint32_t index, uint8_t subnet, uint16_t portBase, uint32_t l2Base)
{
  std::ostringstream address;
  address << "225.0." << (uint32_t) subnet << "." << (index + 1);
  Bearer bearer;
  bearer.group = Ipv4Address (address.str ().c_str ());
  bearer.port = portBase + index;
  bearer.l2 = l2Base + index;
  return bearer;
}

void
RegisterRris (const NodeContainer &ues, const std::set<double> &rris)
{
  for (uint32_t i = 0; i < ues.GetN (); ++i)
    {
      Ptr<NrV2XUeMac> mac = ues.Get (i)->GetDevice (0)->GetObject<NistLteUeNetDevice> ()->GetMac ();
      for (double rri : rris)
        {
          mac->PushNewRRIValue (rri);
        }
    }
}

namespace {
void
ApplyKeepOnlyNewest (Ptr<Node> ue, uint32_t groupL2, bool keep)
{
  Ptr<NistLteUeNetDevice> dev = ue->GetDevice (0)->GetObject<NistLteUeNetDevice> ();
  if (!dev)
    {
      return;
    }
  Ptr<NistLteUeRrc> rrc = dev->GetRrc ();
  if (!rrc)
    {
      return;
    }
  PointerValue v;
  rrc->GetAttribute ("SidelinkConfiguration", v);
  Ptr<LteUeRrcSl> sl = v.Get<Object> ()->GetObject<LteUeRrcSl> ();
  if (!sl)
    {
      return;
    }
  Ptr<LteSidelinkRadioBearerInfo> slb = sl->GetSidelinkRadioBearer (groupL2);
  if (slb && slb->m_rlc)
    {
      slb->m_rlc->SetAttribute ("KeepOnlyNewestSdu", BooleanValue (keep));
    }
}

}  // namespace

void
Activate (Ptr<NistLteProseHelper> prose, const NetDeviceContainer &ueDevs, const NodeContainer &ues,
          const Bearer &bearer, Time activation, Time sinkStop,
          bool keepOnlyNewest)
{
  Ptr<NistSlTft> tft = Create<NistSlTft> (NistSlTft::BIDIRECTIONAL, bearer.group, bearer.l2);
  prose->ActivateSidelinkBearer (activation, ueDevs, tft);
  PacketSinkHelper sink ("ns3::UdpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), bearer.port));
  ApplicationContainer sinks = sink.Install (ues);
  sinks.Start (activation);
  sinks.Stop (sinkStop);
  for (uint32_t i = 0; i < ues.GetN (); ++i)
    {
      Simulator::Schedule (activation + MilliSeconds (10), &ApplyKeepOnlyNewest,
                           ues.Get (i), bearer.l2, keepOnlyNewest);
    }
}

} // namespace flowbearers
} // namespace ns3
