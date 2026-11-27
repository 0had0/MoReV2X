#include "flow-bearers.h"

#include <ns3/applications-module.h>
#include <ns3/internet-module.h>
#include <ns3/nist-lte-prose-helper.h>
#include <ns3/nist-sl-tft.h>
#include <ns3/nr-v2x-ue-mac.h>
#include <ns3/nr-v2x-ue-net-device.h>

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

void
Activate (Ptr<NistLteProseHelper> prose, const NetDeviceContainer &ueDevs, const NodeContainer &ues,
          const Bearer &bearer, Time activation, Time sinkStop)
{
  Ptr<NistSlTft> tft = Create<NistSlTft> (NistSlTft::BIDIRECTIONAL, bearer.group, bearer.l2);
  prose->ActivateSidelinkBearer (activation, ueDevs, tft);
  PacketSinkHelper sink ("ns3::UdpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), bearer.port));
  ApplicationContainer sinks = sink.Install (ues);
  sinks.Start (activation);
  sinks.Stop (sinkStop);
}

} // namespace flowbearers
} // namespace ns3
