/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * ETSI facilities scenarios on NR-V2X Mode 2 (docs/designs/etsi-facilities.md).
 *
 *   ITS --Facilities=1 --Scenario=intersection --Planner=intersection ...
 *
 * Stage S0 skeleton: parses and checks the options of section 4.9, prints them and stops.
 * Radio, mobility and the facilities stack come in the later stages (section 7).
 */

#include <ns3/core-module.h>
#include <ns3/facilities-helper.h>
#include "common/flow-bearers.h"

#include <iostream>
#include <set>
#include <string>

NS_LOG_COMPONENT_DEFINE ("ItsScenario");

using namespace ns3;

namespace {

void
CheckChoice (const std::string &option, const std::string &value, const std::set<std::string> &allowed)
{
  if (allowed.count (value) == 0)
    {
      std::string list;
      for (const std::string &a : allowed)
        {
          list += (list.empty () ? "" : ", ") + a;
        }
      NS_ABORT_MSG ("--" << option << "=" << value << ": expected one of " << list);
    }
}

} // namespace

int
main (int argc, char *argv[])
{
  bool facilities = false, cam = true, mcm = false, mcmIntent = false, plannerActuation = false, r7 = false;
  bool ldmMonitor = false;
  std::string planner = "none", plannerMode = "decentralized", ldmMonitorStations = "every10";
  double monitorRange = 150;
  std::string sizeModel = "scenarios/facilities/size_model.csv";
  std::string bearers = "scenarios/facilities/bearers.yaml";
  std::string mcmContent = "scenarios/facilities/mcm_content.yaml";
  std::string scenario = "none";
  int64_t facStreamBase = 100000;
  uint32_t refPoolSubchannels = 2, refSubchannelSize = 10, refMcs = 14, refBandwidthMHz = 20, refNumerology = 1;

  CommandLine cmd;
  cmd.AddValue ("Facilities", "Facilities layer on (1) or off (0)", facilities);
  cmd.AddValue ("Cam", "CA basic service", cam);
  cmd.AddValue ("Mcm", "MC basic service", mcm);
  cmd.AddValue ("McmIntent", "Intent MCMs by rule R2", mcmIntent);
  cmd.AddValue ("Planner", "none, foresee, intersection", planner);
  cmd.AddValue ("PlannerMode", "decentralized, centralized", plannerMode);
  cmd.AddValue ("PlannerActuation", "0: open loop, 1: TraCI actuation (live only)", plannerActuation);
  cmd.AddValue ("R7", "Bystander rate cut (sets NrV2XUePhy::CbrForAllUes)", r7);
  cmd.AddValue ("LdmMonitor", "Write ldm_monitor.csv every 100 ms", ldmMonitor);
  cmd.AddValue ("LdmMonitorStations", "all, every10, or a list of station ids", ldmMonitorStations);
  cmd.AddValue ("MonitorRange", "Completeness range R of the LDM monitor (m)", monitorRange);
  cmd.AddValue ("SizeModel", "Size model CSV", sizeModel);
  cmd.AddValue ("Bearers", "Bearer table YAML", bearers);
  cmd.AddValue ("FacStreamBase", "First RNG stream of the facilities module", facStreamBase);
  cmd.AddValue ("RefPoolSubchannels", "Reference pool for the TB budget: subchannels", refPoolSubchannels);
  cmd.AddValue ("RefSubchannelSize", "Reference pool: subchannel size (RBs)", refSubchannelSize);
  cmd.AddValue ("RefMcs", "Reference pool: MCS (0-27)", refMcs);
  cmd.AddValue ("RefBandwidthMHz", "Reference pool: channel bandwidth (MHz)", refBandwidthMHz);
  cmd.AddValue ("RefNumerology", "Reference pool: numerology (0, 1, 2)", refNumerology);
  cmd.AddValue ("McmContent", "Frozen MCM content YAML (trajectory points, max advices)", mcmContent);
  cmd.AddValue ("Scenario", "none, foresee_highway, intersection", scenario);
  cmd.Parse (argc, argv);

  CheckChoice ("Planner", planner, {"none", "foresee", "intersection"});
  CheckChoice ("PlannerMode", plannerMode, {"decentralized", "centralized"});
  CheckChoice ("Scenario", scenario, {"none", "foresee_highway", "intersection"});
  NS_ABORT_MSG_IF (refMcs > 27, "--RefMcs goes from 0 to 27");
  NS_ABORT_MSG_IF (refNumerology > 2, "--RefNumerology: 0, 1 or 2");
  NS_ABORT_MSG_IF (refPoolSubchannels == 0 || refSubchannelSize == 0, "the reference pool is empty");
  NS_ABORT_MSG_IF (monitorRange <= 0, "--MonitorRange must be positive");

  FacilitiesHelper helper;
  helper.SetStreamBase (facStreamBase);

  std::cout << "ITS (stage S0 skeleton)\nFacilities=" << facilities << " Cam=" << cam << " Mcm=" << mcm
            << " McmIntent=" << mcmIntent << " Planner=" << planner << " PlannerMode=" << plannerMode
            << " PlannerActuation=" << plannerActuation << " R7=" << r7 << " LdmMonitor=" << ldmMonitor
            << " LdmMonitorStations=" << ldmMonitorStations << " MonitorRange=" << monitorRange
            << "\nSizeModel=" << sizeModel << " Bearers=" << bearers << " McmContent=" << mcmContent
            << " FacStreamBase=" << helper.GetStreamBase () << "\nReference pool: " << refPoolSubchannels << " x "
            << refSubchannelSize << " RB, MCS " << refMcs << ", " << refBandwidthMHz << " MHz, mu = " << refNumerology
            << "\nScenario=" << scenario << std::endl;
  // Facilities bearers will sit on 225.0.1.k, apart from the QOS flows on 225.0.0.k
  flowbearers::Bearer first = flowbearers::MakeBearer (0, 1, 8100, 101);
  std::cout << "first facilities bearer: " << first.group << ":" << first.port << " L2 " << first.l2 << std::endl;
  NS_ABORT_MSG_IF (facilities, "--Facilities=1: the facilities layer is not implemented yet (stage S0)");
  return 0;
}
