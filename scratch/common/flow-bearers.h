// Sidelink bearers of a multi-flow scenario: one multicast group, UDP port and L2 id per flow,
// so each flow has its own logical channel and its own Mode 2 process in every UE.
// Shared by QOS.cc and ITS.cc. No static objects: every call creates its objects in the order
// QOS created them before the split, because MoReV2X assigns no RNG streams and any change in
// the order of object creation could change the draws.
#ifndef MOREV2X_FLOW_BEARERS_H
#define MOREV2X_FLOW_BEARERS_H

#include <ns3/ipv4-address.h>
#include <ns3/net-device-container.h>
#include <ns3/node-container.h>
#include <ns3/nstime.h>
#include <ns3/ptr.h>

#include <set>
#include <stdint.h>

namespace ns3 {

class NistLteProseHelper;

namespace flowbearers {

struct Bearer
{
  Ipv4Address group;
  uint16_t port;
  uint32_t l2;   // destination L2 id of the TFT
};

/**
 * Address of the bearer with this index: group 225.0.<subnet>.<index + 1>, port
 * <portBase + index>, L2 id <l2Base + index>. QOS uses subnet 0, port base 8000, L2 base 1.
 */
Bearer MakeBearer (uint32_t index, uint8_t subnet = 0, uint16_t portBase = 8000, uint32_t l2Base = 1);

/** Registers every RRI (ms) with the MAC of every UE, as the MAC asserts on unknown RRIs */
void RegisterRris (const NodeContainer &ues, const std::set<double> &rris);

/**
 * Activates the bearer on every UE at activation and installs a UDP sink on its port, running
 * from activation to sinkStop. The TFT is bidirectional.
 *
 * keepOnlyNewest selects the RLC queue policy of this flow's sidelink bearer on every UE:
 * true  - a new SDU flushes the ones still waiting (state announcements: freshness over
 *         completeness, bounds the queue under load);
 * false - SDUs queue normally (transactional messages: every SDU is unique and must survive
 *         concurrent arrivals, e.g. the legs of simultaneous negotiation sessions).
 */
void Activate (Ptr<NistLteProseHelper> prose, const NetDeviceContainer &ueDevs, const NodeContainer &ues,
               const Bearer &bearer, Time activation, Time sinkStop,
               bool keepOnlyNewest = true);

} // namespace flowbearers
} // namespace ns3

#endif // MOREV2X_FLOW_BEARERS_H
