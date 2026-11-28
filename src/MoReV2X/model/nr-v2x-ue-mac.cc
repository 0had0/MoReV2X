/* -*-  Mode: C++; c-file-style: "gnu"; indent-tabs-mode:nil; -*- */
/*
 * Copyright (c) 2011 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation;
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 * Author: Nicola Baldo  <nbaldo@cttc.es>
 * Author: Marco Miozzo <mmiozzo@cttc.es>
 * Modified by: NIST
 * Modified by: Luca Lusvarghi <luca.lusvarghi5@unimore.it>
 */



#include <ns3/log.h>
#include <ns3/abort.h>
#include <ns3/pointer.h>
#include <ns3/packet.h>
#include <ns3/packet-burst.h>
#include <ns3/random-variable-stream.h>
#include "nist-lte-net-device.h"
#include "nr-v2x-ue-mac.h"
#include "nr-v2x-ue-net-device.h"
#include "nist-lte-radio-bearer-tag.h"
#include <ns3/nist-lte-control-messages.h>
#include <ns3/simulator.h>
#include <ns3/nist-lte-common.h>
#include <ns3/string.h>
#include <ns3/enum.h>
#include <inttypes.h>  
#include <ns3/boolean.h>
#include <bitset>
#include <cmath>
#include <algorithm>
#include <unordered_set>

#include <iostream>
#include <fstream>

#include "nr-v2x-utils.h"

#include <ns3/node-container.h>

namespace ns3 {

NS_LOG_COMPONENT_DEFINE ("NrV2XUeMac");

// Bytes a TB must hold on top of the queue the RLC reports: after NotifyTxOpportunity the MAC
// checks that the queue is below the TB minus the RLC header, and MoReV2X does not segment
static const uint32_t RLC_UM_HEADER_BYTES = 2;

NS_OBJECT_ENSURE_REGISTERED (NrV2XUeMac);

////////////////////
// SAP forwarders //
////////////////////


class NistUeMemberLteUeCmacSapProvider : public NistLteUeCmacSapProvider
{
public:
	NistUeMemberLteUeCmacSapProvider (NrV2XUeMac* mac);

	// inherited from NistLteUeCmacSapProvider
	virtual void ConfigureRach (NistRachConfig rc);
	virtual void StartContentionBasedRandomAccessProcedure ();
	virtual void StartNonContentionBasedRandomAccessProcedure (uint16_t rnti, uint8_t preambleId, uint8_t prachMask);
	virtual void AddLc (uint8_t lcId, NistLteUeCmacSapProvider::NistLogicalChannelConfig lcConfig, NistLteMacSapUser* msu);
	virtual void AddLc (uint8_t lcId, uint32_t srcL2Id, uint32_t dstL2Id, NistLteUeCmacSapProvider::NistLogicalChannelConfig lcConfig, NistLteMacSapUser* msu);
	virtual void RemoveLc (uint8_t lcId);
	virtual void RemoveLc (uint8_t lcId, uint32_t srcL2Id, uint32_t dstL2Id);
	virtual void Reset ();
        //Communication
	virtual void AddSlTxPool (uint32_t dstL2Id, Ptr<SidelinkTxCommResourcePool> pool);
	virtual void RemoveSlTxPool (uint32_t dstL2Id);
	virtual void SetSlRxPools (std::list<Ptr<SidelinkRxCommResourcePool> > pools);
	virtual void AddSlDestination (uint32_t destination);
	virtual void RemoveSlDestination (uint32_t destination);
        //Discovery
        virtual void AddSlTxPool (Ptr<SidelinkTxDiscResourcePool> pool);
        virtual void RemoveSlTxPool ();
        virtual void SetSlRxPools (std::list<Ptr<SidelinkRxDiscResourcePool> > pools);
        virtual void ModifyDiscTxApps (std::list<uint32_t> apps);
        virtual void ModifyDiscRxApps (std::list<uint32_t> apps);
  
	virtual void SetRnti (uint16_t rnti);
	// added to handle LC priority
	virtual void AddLCPriority ( uint8_t rnti, uint8_t lcid, uint8_t priority);

private:
	NrV2XUeMac* m_mac;
};


NistUeMemberLteUeCmacSapProvider::NistUeMemberLteUeCmacSapProvider (NrV2XUeMac* mac)
: m_mac (mac)
{
}

void 
NistUeMemberLteUeCmacSapProvider::ConfigureRach (NistRachConfig rc)
{
	m_mac->DoConfigureRach (rc);
}

void
NistUeMemberLteUeCmacSapProvider::StartContentionBasedRandomAccessProcedure ()
{
	m_mac->DoStartContentionBasedRandomAccessProcedure ();
}

void
NistUeMemberLteUeCmacSapProvider::StartNonContentionBasedRandomAccessProcedure (uint16_t rnti, uint8_t preambleId, uint8_t prachMask)
{
	m_mac->DoStartNonContentionBasedRandomAccessProcedure (rnti, preambleId, prachMask);
}


void
NistUeMemberLteUeCmacSapProvider::AddLc (uint8_t lcId, NistLogicalChannelConfig lcConfig, NistLteMacSapUser* msu)
{
	m_mac->DoAddLc (lcId, lcConfig, msu);
}

void
NistUeMemberLteUeCmacSapProvider::AddLc (uint8_t lcId, uint32_t srcL2Id, uint32_t dstL2Id, NistLogicalChannelConfig lcConfig, NistLteMacSapUser* msu)
{
	m_mac->DoAddLc (lcId, srcL2Id, dstL2Id, lcConfig, msu);
}

void
NistUeMemberLteUeCmacSapProvider::RemoveLc (uint8_t lcid)
{
	m_mac->DoRemoveLc (lcid);
}

void
NistUeMemberLteUeCmacSapProvider::RemoveLc (uint8_t lcid, uint32_t srcL2Id, uint32_t dstL2Id)
{
	m_mac->DoRemoveLc (lcid, srcL2Id, dstL2Id);
}

void
NistUeMemberLteUeCmacSapProvider::Reset ()
{
	m_mac->DoReset ();
}

void
NistUeMemberLteUeCmacSapProvider::AddSlTxPool (Ptr<SidelinkTxDiscResourcePool> pool)
{
  m_mac->DoAddSlTxPool (pool);
}

void
NistUeMemberLteUeCmacSapProvider::RemoveSlTxPool ()
{
  m_mac->DoRemoveSlTxPool ();
}
  
void
NistUeMemberLteUeCmacSapProvider::SetSlRxPools (std::list<Ptr<SidelinkRxDiscResourcePool> > pools)
{
  m_mac->DoSetSlRxPools (pools);
}

void
NistUeMemberLteUeCmacSapProvider::AddSlTxPool (uint32_t dstL2Id, Ptr<SidelinkTxCommResourcePool> pool)
{
	m_mac->DoAddSlTxPool (dstL2Id, pool);
}

void
NistUeMemberLteUeCmacSapProvider::RemoveSlTxPool (uint32_t dstL2Id)
{
	m_mac->DoRemoveSlTxPool (dstL2Id);
}

void
NistUeMemberLteUeCmacSapProvider::SetSlRxPools (std::list<Ptr<SidelinkRxCommResourcePool> > pools)
{
	m_mac->DoSetSlRxPools (pools);
}

void
NistUeMemberLteUeCmacSapProvider::AddSlDestination (uint32_t destination)
{
	m_mac->DoAddSlDestination (destination);
}

void
NistUeMemberLteUeCmacSapProvider::RemoveSlDestination (uint32_t destination)
{
	m_mac->DoRemoveSlDestination (destination);
}

void
NistUeMemberLteUeCmacSapProvider::SetRnti (uint16_t rnti)
{
	m_mac->DoSetRnti (rnti);
}

void
NistUeMemberLteUeCmacSapProvider::ModifyDiscTxApps (std::list<uint32_t> apps)
{
  m_mac->DoModifyDiscTxApps (apps);
}

void
NistUeMemberLteUeCmacSapProvider::ModifyDiscRxApps (std::list<uint32_t> apps)
{
  m_mac->DoModifyDiscRxApps (apps);
}

// added function to handle priority for LC 
void 
NistUeMemberLteUeCmacSapProvider::AddLCPriority ( uint8_t rnti, uint8_t lcid, uint8_t priority)
{
	m_mac->DoAddLCPriority (rnti, lcid, priority);
}  

class NistUeMemberLteMacSapProvider : public NistLteMacSapProvider
{
public:
	NistUeMemberLteMacSapProvider (NrV2XUeMac* mac);

	// inherited from NistLteMacSapProvider
	virtual void TransmitPdu (NistTransmitPduParameters params);
	virtual void ReportBufferNistStatus (NistReportBufferNistStatusParameters params);

private:
	NrV2XUeMac* m_mac;
};


NistUeMemberLteMacSapProvider::NistUeMemberLteMacSapProvider (NrV2XUeMac* mac)
: m_mac (mac)
{
}

void
NistUeMemberLteMacSapProvider::TransmitPdu (NistTransmitPduParameters params)
{
	m_mac->DoTransmitPdu (params);
}


void
NistUeMemberLteMacSapProvider::ReportBufferNistStatus (NistReportBufferNistStatusParameters params)
{
	m_mac->DoReportBufferNistStatus (params);
}




class NistUeMemberLteUePhySapUser : public NistLteUePhySapUser
{
public:
	NistUeMemberLteUePhySapUser (NrV2XUeMac* mac);

	// inherited from NistLtePhySapUser
	virtual void ReceivePhyPdu (Ptr<Packet> p);
	virtual void SubframeIndication (uint32_t frameNo, uint32_t subframeNo);
	virtual void ReceiveNistLteControlMessage (Ptr<NistLteControlMessage> msg);
	virtual void NotifyChangeOfTiming (uint32_t frameNo, uint32_t subframeNo);

        virtual void ReportPsschRsrp (Time time, uint16_t rbStart, uint16_t rbLen, double rsrpDb);
        virtual void ReportPsschRsrpReservation (Time time, uint16_t rbStart, uint16_t rbLen, double rsrpDb, SidelinkCommResourcePool::SubframeInfo receivedSubframe, SidelinkCommResourcePool::SubframeInfo reservedSubframe, uint32_t CreselRx, uint32_t nodeId, double RRI, bool isReTx, bool isSameTB, uint8_t priority);
        virtual void StoreTxInfo (SidelinkCommResourcePool::SubframeInfo subframe, uint16_t rbStart, uint16_t rbLen);

private:
	NrV2XUeMac* m_mac;
};

NistUeMemberLteUePhySapUser::NistUeMemberLteUePhySapUser (NrV2XUeMac* mac) : m_mac (mac)
{

}

void
NistUeMemberLteUePhySapUser::ReceivePhyPdu (Ptr<Packet> p)
{
	m_mac->DoReceivePhyPdu (p);
}


void
NistUeMemberLteUePhySapUser::SubframeIndication (uint32_t frameNo, uint32_t subframeNo)
{
	m_mac->DoSubframeIndication (frameNo, subframeNo);
}

void
NistUeMemberLteUePhySapUser::ReceiveNistLteControlMessage (Ptr<NistLteControlMessage> msg)
{
	m_mac->DoReceiveNistLteControlMessage (msg);
}

void
NistUeMemberLteUePhySapUser::NotifyChangeOfTiming (uint32_t frameNo, uint32_t subframeNo)
{
	m_mac->DoNotifyChangeOfTiming (frameNo, subframeNo);
}


void
NistUeMemberLteUePhySapUser::ReportPsschRsrp (Time time, uint16_t rbStart, uint16_t rbLen, double rsrpDb)
{
	m_mac->DoReportPsschRsrp (time, rbStart, rbLen, rsrpDb);

}

void
NistUeMemberLteUePhySapUser::ReportPsschRsrpReservation (Time time, uint16_t rbStart, uint16_t rbLen, double rsrpDb, SidelinkCommResourcePool::SubframeInfo receivedSubframe, SidelinkCommResourcePool::SubframeInfo reservedSubframe, uint32_t CreselRx, uint32_t nodeId, double RRI, bool isReTx,  bool isSameTB, uint8_t priority)
{
	m_mac->DoReportPsschRsrpReservation (time, rbStart, rbLen, rsrpDb, receivedSubframe, reservedSubframe, CreselRx, nodeId, RRI, isReTx, isSameTB, priority);
}

void
NistUeMemberLteUePhySapUser::StoreTxInfo (SidelinkCommResourcePool::SubframeInfo subframe, uint16_t rbStart, uint16_t rbLen)
{
       m_mac->DoStoreTxInfo (subframe, rbStart, rbLen);
}



//////////////////////////////////////////////////////////
// NrV2XUeMac methods
/////////////////////////////////////////////////////////


std::vector<NrV2XUeMac::UeSelectionInfo> NrV2XUeMac::SelectedGrants;
std::ofstream NrV2XUeMac::s_rcsLog;
double NrV2XUeMac::prevPrintTime_selection = 0.0;

std::vector<NrV2XUeMac::UeReEvaluationInfo> NrV2XUeMac::ReEvaluationStats;
double NrV2XUeMac::prevPrintTime_reEvaluation = 0.0;

std::vector<NrV2XUeMac::TxPacketInfo> NrV2XUeMac::TxPacketsStats;
double NrV2XUeMac::prevPrintTime_packetInfo = 0.0;

std::map<uint32_t, NrV2XUeMac::ReservationsInfo> NrV2XUeMac::ReservationsStats;
double NrV2XUeMac::prevPrintTime_reservations = 0.0;



TypeId
NrV2XUeMac::GetTypeId (void)
{
	static TypeId tid = TypeId ("ns3::NrV2XUeMac")
		.SetParent<Object> ()
		.AddConstructor<NrV2XUeMac> ()
		.AddAttribute ("SlGrantMcs",
					"The MCS of the SL grant, must be [0..15] (default 0)",
					UintegerValue (0),
					MakeUintegerAccessor (&NrV2XUeMac::m_slGrantMcs),
					MakeUintegerChecker<uint8_t> ())
                .AddAttribute ("RandomV2VSelection",
                                        "Whether the resources for V2V transmissions are randomly selected in UE_SELECTED mode (default false)",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_randomSelection),
                                        MakeBooleanChecker ())
		.AddTraceSource ("SlUeScheduling",
					"Information regarding SL UE scheduling",
					MakeTraceSourceAccessor (&NrV2XUeMac::m_slUeScheduling),
					"ns3::NistSlUeMacStatParameters::TracedCallback")
		.AddTraceSource ("SlSharedChUeScheduling",
					"Information regarding SL Shared Channel UE scheduling",
					MakeTraceSourceAccessor (&NrV2XUeMac::m_slSharedChUeScheduling),
					"ns3::NistSlUeMacStatParameters::TracedCallback")
   		 // Added to trace the transmission of discovery message
                .AddAttribute ("ListL2Enabled",
                                        "Enable List L2 of Mode 4 SSPS",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_List2Enabled),
                                        MakeBooleanChecker ())
                .AddAttribute ("UseRxCresel",
                                        "Use the received SCI reselection counter",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_useRxCresel),
                                        MakeBooleanChecker ())
                .AddAttribute ("DynamicScheduling",
                                        "Enable Mode 2 Dynamic Scheduling",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_dynamicScheduling),
                                        MakeBooleanChecker ())
                .AddAttribute ("MixedTraffic",
                                        "Mixed traffic scheduling",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_mixedTraffic),
                                        MakeBooleanChecker ())
                .AddAttribute ("OneShot",
                                        "Use one-shot transmission when a reselection is triggered",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_oneShot),
                                        MakeBooleanChecker ())
		.AddAttribute ("RSRPthreshold",
					"The RSRP threshold used for excluding reserved resources",
					DoubleValue (-128.0),
					MakeDoubleAccessor (&NrV2XUeMac::m_rsrpThreshold),
					MakeDoubleChecker<double> ())
                .AddAttribute ("EnableReTx",
                                        "Enable Re-transmissions",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_EnableReTx),
                                        MakeBooleanChecker ())
		.AddAttribute ("SubchannelSize",
					"The Subchannel size (in RBs)",
					UintegerValue (10),
					MakeUintegerAccessor (&NrV2XUeMac::m_nsubCHsize),
					MakeUintegerChecker<uint16_t> ())
		.AddAttribute ("RBsBandwidth",
					"The bandwidth at MAC sublayer (in RBs)",
					UintegerValue (50),
					MakeUintegerAccessor (&NrV2XUeMac::m_BW_RBs),
					MakeUintegerChecker<uint16_t> ())
		.AddAttribute ("SlotDuration",
					"The NR-V2X time slot duration",
					DoubleValue (1.0),
					MakeDoubleAccessor (&NrV2XUeMac::m_slotDuration),
					MakeDoubleChecker<double> ())
		.AddAttribute ("NumerologyIndex",
					"The NR-V2X numerology index",
					UintegerValue (0),
					MakeUintegerAccessor (&NrV2XUeMac::m_numerologyIndex),
					MakeUintegerChecker<uint16_t> ())
                .AddAttribute ("AllowReEvaluation",
                                        "Enable the re-evaluation mechanism",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_reEvaluation),
                                        MakeBooleanChecker ())
                .AddAttribute ("AllSlotsReEvaluation",
                                        "Re-evaluation performed according to the all-slots solution",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_allSlotsReEvaluation),
                                        MakeBooleanChecker ())
                .AddAttribute ("UMHReEvaluation",
                                        "Re-evaluation check performed only on re-transmissions",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_UMHvariant),
                                        MakeBooleanChecker ())
                .AddAttribute ("FrequencyReuse",
                                        "Enable frequency-reuse scheduling",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_FreqReuse),
                                        MakeBooleanChecker ())
                .AddAttribute ("AdaptiveScheduling",
                                        "Mixed traffic simulations: enable adaptive scheduling (SPS periodic, DS aperiodic)",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_AdaptiveScheduling),
                                        MakeBooleanChecker ())
                .AddAttribute ("AdaptiveReservation",
                                        "Adapt the RRI and the keep probability to the sensed channel load",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_adaptiveReservation),
                                        MakeBooleanChecker ())
                .AddAttribute ("AdaptiveRriMin", "Smallest adaptive RRI (ms)", DoubleValue (20.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_adaptiveRriMin),
                                        MakeDoubleChecker<double> (1.0))
                .AddAttribute ("AdaptiveRriMax", "Largest adaptive RRI (ms)", DoubleValue (100.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_adaptiveRriMax),
                                        MakeDoubleChecker<double> (1.0))
                .AddAttribute ("AdaptiveRriDelta", "Change of the adaptive RRI in one update (ms)", DoubleValue (40.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_adaptiveRriDelta),
                                        MakeDoubleChecker<double> (0.0))
                .AddAttribute ("AdaptiveFreeLow", "Sensed free ratio below which the UE backs off", DoubleValue (0.3),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_adaptiveFreeLow),
                                        MakeDoubleChecker<double> (0.0, 1.0))
                .AddAttribute ("AdaptiveFreeHigh", "Sensed free ratio above which the UE speeds up", DoubleValue (0.5),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_adaptiveFreeHigh),
                                        MakeDoubleChecker<double> (0.0, 1.0))
                .AddAttribute ("AdaptiveWindow", "Sensing history behind the free ratio (ms)", DoubleValue (100.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_adaptiveWindow),
                                        MakeDoubleChecker<double> (1.0))
                .AddAttribute ("Pkeep",
                                        "Probability of keeping the resources when the reselection counter expires",
                                        DoubleValue (0.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_keepProbability),
                                        MakeDoubleChecker<double> (0.0, 1.0))
                .AddAttribute ("LegacyEvenUeOneShot",
                                        "Force Cresel=1 on even RNTIs, as upstream MoReV2X v4.1 did unconditionally",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_legacyEvenUeOneShot),
                                        MakeBooleanChecker ())
                .AddAttribute ("Rcs",
                                        "Repeated Contention Scheduling (Rolich et al. 2026) instead of the sensing-based selection",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_rcs),
                                        MakeBooleanChecker ())
                .AddAttribute ("RcsFrame",
                                        "RCS frame duration Tf (ms)",
                                        DoubleValue (10.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_rcsFrame),
                                        MakeDoubleChecker<double> (0.0))
                .AddAttribute ("RcsContentionTime",
                                        "RCS contention time at the start of each frame (ms)",
                                        DoubleValue (1.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_rcsContentionTime),
                                        MakeDoubleChecker<double> (0.0))
                .AddAttribute ("PriorityAwareSensing",
                                        "Use the SCI priority in sensing: the RSRP threshold of step 5 depends on the pair "
                                        "(received priority, own priority) and X% of step 6 on the own priority, TS 38.214 8.1.4",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_priorityAwareSensing),
                                        MakeBooleanChecker ())
                .AddAttribute ("PriorityThresholdStep",
                                        "With PriorityAwareSensing and no ThresRsrpList: threshold = RSRPthreshold + step * (rxPriority - txPriority) dB",
                                        DoubleValue (3.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_priorityThresholdStep),
                                        MakeDoubleChecker<double> ())
                .AddAttribute ("ThresRsrpList",
                                        "sl-ThresRSRP-List: 64 comma-separated thresholds in dBm, 0-based entry (txPriority-1)*8 + (rxPriority-1), "
                                        "that is field p_i + (p_j - 1) * 8 of TS 38.214 8.1.4. "
                                        "Empty: use PriorityThresholdStep",
                                        StringValue (""),
                                        MakeStringAccessor (&NrV2XUeMac::SetThresRsrpList, &NrV2XUeMac::GetThresRsrpList),
                                        MakeStringChecker ())
                .AddAttribute ("SizeThresholdList",
                                        "sl-xPercentage: 8 comma-separated fractions, X of step 6 for priorities 1 to 8. Empty: 0.2 for all",
                                        StringValue (""),
                                        MakeStringAccessor (&NrV2XUeMac::SetSizeThresholdList, &NrV2XUeMac::GetSizeThresholdList),
                                        MakeStringChecker ())
                .AddAttribute ("Preemption",
                                        "Check every announced resource at T3 and re-select it when a reservation of higher priority "
                                        "above its RSRP threshold overlaps it, TS 38.321 5.22.1.1",
                                        BooleanValue (false),
                                        MakeBooleanAccessor (&NrV2XUeMac::m_preemption),
                                        MakeBooleanChecker ())
                .AddAttribute ("PreemptionPriority",
                                        "sl-PreemptionEnable: 0 lets any higher priority pre-empt, p in 1..8 only priorities below p",
                                        UintegerValue (0),
                                        MakeUintegerAccessor (&NrV2XUeMac::m_preemptionPriority),
                                        MakeUintegerChecker<uint8_t> (0, 8))
                .AddAttribute ("OutputPath",
                                        "Specifiy the output path where to store the results",
                                        StringValue ("results/sidelink/"),
                                        MakeStringAccessor (&NrV2XUeMac::m_outputPath),
                                        MakeStringChecker ())
                .AddAttribute ("SavingPeriod",
                                        "The period used to save data",
                                        DoubleValue (1.0),
                                        MakeDoubleAccessor (&NrV2XUeMac::m_savingPeriod),
                                        MakeDoubleChecker<double> ())
;																									;
	return tid;
}


NrV2XUeMac::NrV2XUeMac ()
:  
//   m_RRIvalues ({3, 11, 20, 50, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000})
//   m_RRIvalues ({20, 50, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000})
   m_RRIvalues ({}),
   m_cphySapProvider (0),
   m_bsrPeriodicity (MilliSeconds (1)), // ideal behavior
   m_bsrLast (MilliSeconds (0)),
   m_freshUlBsr (false),
   m_harqProcessId (0),
   m_rnti (0),
   m_rachConfigured (false),
   m_waitingForRaResponse (false),
   m_slBsrPeriodicity (MilliSeconds (1)),
   m_slBsrLast (MilliSeconds (0)),
   m_freshSlBsr (false),   
   m_alreadyUeSelectedSlBsr (false), //to check again whether there is a fresh SL BSR in V2V UE selected mode (Mode 4)
   m_absSFN (0), //the absolute SFN cycle number --> incremented every 1024 frames
   m_millisecondsFromLastAbsSFNUpdate (0), 
//   m_nsubCHsize (10),
   m_L_SubCh (1),
//   m_BW_RBs (50),
   m_maxPDB(110.0),
   m_keepProbability (0.0),
   m_sizeThreshold (0.2),
   m_sensingWindow (1100),
   m_oneShotGrant (false),
   m_raPreambleId (0),
   m_frameNo (0),
   m_subframeNo (0),
   m_slHasDataToTx (false),
   m_validReservation (false),
   m_updateReservation (false),
   m_adaptiveRri (0.0),
   m_discardPdu (false),
   m_priorityAwareSensing (false),
   m_priorityThresholdStep (3.0),
   m_preemption (false),
   m_preemptionPriority (0),
   m_txPriority (0),
   m_txPerTb (0),
   m_currentPoolDst (0),
   m_lastSlTxTime (Seconds (-1))
{
   NS_LOG_FUNCTION (this);
   
   NS_ASSERT_MSG(m_RRIvalues.size() < 16, "Maximum size of the RRI list is 16");
   NS_ASSERT_MSG(m_keepProbability >= 0, "Keep probability must be non-negative");

   m_debugNode = 0;

   ReservationsInfo initEntry;
   initEntry.UnutilizedSubchannelsRatio = {};
   initEntry.UnutilizedReservations = 0;
   initEntry.Reservations = 0;
   initEntry.LatencyReselections = 0;
   initEntry.SizeReselections = 0;
   initEntry.CounterReselections = 0;
   initEntry.TotalTransmissions = 0;

   NodeContainer GlobalContainer = NodeContainer::GetGlobal();
   Ptr<Node> Node;
   for (NodeContainer::Iterator L = GlobalContainer.Begin(); L != GlobalContainer.End(); ++L) 
   {
     Node = *L;
     uint32_t nodeID = Node->GetId();
     if (nodeID > 0)
       NrV2XUeMac::ReservationsStats.insert(std::pair<uint32_t, ReservationsInfo> (nodeID, initEntry));
   }  

   m_prevListUpdate.frameNo = 0;
   m_prevListUpdate.subframeNo = 0;
   m_miUlHarqProcessesPacket.resize (HARQ_PERIOD);
   for (uint8_t i = 0; i < m_miUlHarqProcessesPacket.size (); i++)
   {
     Ptr<PacketBurst> pb = CreateObject <PacketBurst> ();
     m_miUlHarqProcessesPacket.at (i) = pb;
   }
   m_miUlHarqProcessesPacketTimer.resize (HARQ_PERIOD, 0);

   m_macSapProvider = new NistUeMemberLteMacSapProvider (this);
   m_cmacSapProvider = new NistUeMemberLteUeCmacSapProvider (this);
   m_uePhySapUser = new NistUeMemberLteUePhySapUser (this);
   m_raPreambleUniformVariable = CreateObject<UniformRandomVariable> ();

   m_amc = CreateObject <NistLteAmc> ();
   m_NRamc = CreateObject <NrV2XAmc> ();
   m_ueSelectedUniformVariable = CreateObject<UniformRandomVariable> ();
  //m_slDiversity.status = SlDiversity::disabled;//enabled should be default!
  
   m_p1UniformVariable = CreateObject<UniformRandomVariable> ();
   m_resUniformVariable = CreateObject<UniformRandomVariable> ();
   m_evalKeepProb = CreateObject<UniformRandomVariable> (); // Default range is [0,1)

   m_rcs = false;
   m_rcsFrame = 10.0;
   m_rcsContentionTime = 1.0;
   m_rcsHeld = false;
   m_rcsHeldFrame = 0;
   m_rcsHeldDst = 0;
   m_rcsDiscard = false;
}


NrV2XUeMac::~NrV2XUeMac ()
{
	NS_LOG_FUNCTION (this);
}

void
NrV2XUeMac::DoDispose ()
{
  FlushReEvaluationStats (true);
	NS_LOG_FUNCTION (this);
	m_miUlHarqProcessesPacket.clear ();
	delete m_macSapProvider;
	delete m_cmacSapProvider;
	delete m_uePhySapUser;
	Object::DoDispose ();
}

void
NrV2XUeMac::SetNistLteUeCphySapProvider (NistLteUeCphySapProvider * s)
{
  NS_LOG_FUNCTION (this << s);
  m_cphySapProvider = s;
}

NistLteUePhySapUser*
NrV2XUeMac::GetNistLteUePhySapUser (void)
{
	return m_uePhySapUser;
}

void
NrV2XUeMac::SetNistLteUePhySapProvider (NistLteUePhySapProvider* s)
{
	m_uePhySapProvider = s;
}


NistLteMacSapProvider*
NrV2XUeMac::GetNistLteMacSapProvider (void)
{
	return m_macSapProvider;
}

void
NrV2XUeMac::SetNistLteUeCmacSapUser (NistLteUeCmacSapUser* s)
{
	m_cmacSapUser = s;
}

NistLteUeCmacSapProvider*
NrV2XUeMac::GetNistLteUeCmacSapProvider (void)
{
	return m_cmacSapProvider;
}


void
NrV2XUeMac::DoTransmitPdu (NistLteMacSapProvider::NistTransmitPduParameters params)
{
  NS_LOG_FUNCTION (this);
  NS_ASSERT_MSG (m_rnti == params.rnti, "RNTI mismatch between RLC and MAC");
  if (params.srcL2Id == 0)
  {
    NistLteRadioBearerTag tag (params.rnti, params.lcid, 0 /* UE works in SISO mode*/);
    params.pdu->AddPacketTag (tag);
    // store pdu in HARQ buffer
    m_miUlHarqProcessesPacket.at (m_harqProcessId)->AddPacket (params.pdu);
    m_miUlHarqProcessesPacketTimer.at (m_harqProcessId) = HARQ_PERIOD;
    m_uePhySapProvider->SendMacPdu (params.pdu);
  }
  else
  {
    NS_LOG_INFO ("Transmitting sidelink PDU");
    if (m_discardPdu)
    {
      NS_LOG_INFO ("Discarding the sidelink PDU");
      return;
    }
    //find transmitting pool
    std::map <uint32_t, PoolInfo>::iterator poolIt = m_sidelinkTxPoolsMap.find (params.dstL2Id);
    NS_ASSERT (poolIt!= m_sidelinkTxPoolsMap.end());
    if (m_rcsDiscard)
    {
      NS_LOG_INFO ("RCS: the packet missed its delay budget, PDU discarded");
      return;
    }
    NistLteRadioBearerTag tag (params.rnti, params.lcid, params.srcL2Id, params.dstL2Id);
    params.pdu->AddPacketTag (tag);
    // store pdu in HARQ buffer
    poolIt->second.m_miSlHarqProcessPacket->AddPacket (params.pdu);
    m_uePhySapProvider->SendMacPdu (params.pdu);
  }
}

void
NrV2XUeMac::DoReportBufferNistStatus (NistLteMacSapProvider::NistReportBufferNistStatusParameters params)
{
  NS_LOG_FUNCTION (this << (uint32_t) params.lcid);
  if (params.srcL2Id == 0)
  {
    NS_FATAL_ERROR("Scheduler not available");
  } 
  else
  {
    NS_LOG_INFO ("Reporting for sidelink");
    //sidelink BSR
    std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::iterator it;
    // m_slBsrReceived is the last BSR received from the RLC layer. I have to update it with the content of the "params" container coming from above
//  std::printf ("Message type: %" PRIu32 ", PDB: %" PRIu32 " and Traffic type: %" PRIu32 "\n", params.V2XMessageType, params.V2XPdb, params.V2XTrafficType);
    SidelinkLcIdentifier sllcid;
    sllcid.lcId = params.lcid;
    sllcid.srcL2Id = params.srcL2Id;
    sllcid.dstL2Id = params.dstL2Id;
    it = m_slBsrReceived.find (sllcid);
    if (it != m_slBsrReceived.end ())
    {
      // update entry
      (*it).second = params;
    }
    else
    {
      m_slBsrReceived.insert (std::pair<SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters> (sllcid, params));
    }
    m_freshSlBsr = true;
  }
}


void
NrV2XUeMac::SendReportBufferNistStatus (void)
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void
NrV2XUeMac::SendSidelinkReportBufferStatus (void)
{
	NS_LOG_FUNCTION (this);

	if (m_rnti == 0)
	{
		NS_LOG_INFO ("MAC not initialized, BSR deferred");
		return;
	}

	//check if we have at scheduled pools
	bool scheduled = false;
	for (std::map <uint32_t, PoolInfo >::iterator slTxPoolIt = m_sidelinkTxPoolsMap.begin (); slTxPoolIt != m_sidelinkTxPoolsMap.end () && !scheduled; slTxPoolIt++)
	{
		if (slTxPoolIt->second.m_pool->GetSchedulingType () == SidelinkCommResourcePool::SCHEDULED)
			scheduled = true;
	}



	if (m_slBsrReceived.size () == 0 || !scheduled) 
	{
		NS_LOG_INFO (this << " No SL BSR report to transmit. SL BSR size=" << m_slBsrReceived.size ());
		return;
	}
	NistMacCeListElement_s bsr;
	bsr.m_rnti = m_rnti;
	bsr.m_macCeType = NistMacCeListElement_s::SLBSR;

	// SL BSR is reported for each Group Index

	std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::iterator it;

	std::vector<uint32_t> queue (4, 0); //TODO: change to create based on the number of destinations, initialized to 0
	for (it = m_slBsrReceived.begin (); it != m_slBsrReceived.end (); it++)
	{
		//uint8_t lcid = it->first.lcId;
		uint32_t dstL2Id = it->first.dstL2Id;

		std::map <SidelinkLcIdentifier, NistLcInfo>::iterator slLcInfoMapIt;
		slLcInfoMapIt = m_slLcInfoMap.find (it->first);
		NS_ASSERT (slLcInfoMapIt !=  m_slLcInfoMap.end ());
		//TODO: find the mapping between the destination and the group index (must be provided by RRC)
		//uint8_t lcg = slLcInfoMapIt->second.lcConfig.logicalChannelGroup;
		//queue.at (lcg) += ((*it).second.txQueueSize + (*it).second.retxQueueSize + (*it).second.statusPduSize);
		std::map <uint32_t, PoolInfo >::iterator slTxPoolIt;
		slTxPoolIt = m_sidelinkTxPoolsMap.find (dstL2Id);
		Ptr<SidelinkTxCommResourcePool> pool = DynamicCast<SidelinkTxCommResourcePool> (slTxPoolIt->second.m_pool);
		NS_ASSERT (slTxPoolIt != m_sidelinkTxPoolsMap.end ());
		if (pool->GetSchedulingType() == SidelinkCommResourcePool::SCHEDULED)
		{
			queue.at (pool->GetIndex()) += ((*it).second.txQueueSize + (*it).second.retxQueueSize + (*it).second.statusPduSize);
		}
	}

	// store
	bsr.m_macCeValue.m_bufferNistStatus.push_back (NistBufferSizeLevelBsr::BufferSize2BsrId (queue.at (0)));
	bsr.m_macCeValue.m_bufferNistStatus.push_back (NistBufferSizeLevelBsr::BufferSize2BsrId (queue.at (1)));
	bsr.m_macCeValue.m_bufferNistStatus.push_back (NistBufferSizeLevelBsr::BufferSize2BsrId (queue.at (2)));
	bsr.m_macCeValue.m_bufferNistStatus.push_back (NistBufferSizeLevelBsr::BufferSize2BsrId (queue.at (3)));

	// create the feedback to eNB
	Ptr<NistBsrLteControlMessage> msg = Create<NistBsrLteControlMessage> ();
	msg->SetBsr (bsr);
	m_uePhySapProvider->SendNistLteControlMessage (msg);

}


void 
NrV2XUeMac::RandomlySelectAndSendRaPreamble ()
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void
NrV2XUeMac::SendRaPreamble (bool contention)
{
   NS_LOG_FUNCTION (this << (uint32_t) m_raPreambleId << contention);
   //Useless
}

void 
NrV2XUeMac::StartWaitingForRaResponse ()
{
	NS_LOG_FUNCTION (this);
	m_waitingForRaResponse = true;
}

void 
NrV2XUeMac::RecvRaResponse (NistBuildNistRarListElement_s raResponse)
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void 
NrV2XUeMac::RaResponseTimeout (bool contention)
{
   NS_LOG_FUNCTION (this << contention);
   //Useless
}

void 
NrV2XUeMac::DoConfigureRach (NistLteUeCmacSapProvider::NistRachConfig rc)
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void 
NrV2XUeMac::DoStartContentionBasedRandomAccessProcedure ()
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void 
NrV2XUeMac::DoStartNonContentionBasedRandomAccessProcedure (uint16_t rnti, uint8_t preambleId, uint8_t prachMask)
{
   NS_LOG_FUNCTION (this << " rnti" << rnti);
   //Useless
}

void
NrV2XUeMac::DoAddLc (uint8_t lcId,  NistLteUeCmacSapProvider::NistLogicalChannelConfig lcConfig, NistLteMacSapUser* msu)
{
	NS_LOG_FUNCTION (this << " lcId" << (uint32_t) lcId);
	NS_ASSERT_MSG (m_lcInfoMap.find (lcId) == m_lcInfoMap.end (), "cannot add channel because LCID " << lcId << " is already present");
       
	NistLcInfo lcInfo;
	lcInfo.lcConfig = lcConfig;
	lcInfo.macSapUser = msu;
	m_lcInfoMap[lcId] = lcInfo;
}

// added function to handle LC priority 
void
NrV2XUeMac::DoAddLCPriority ( uint8_t rnti, uint8_t lcid, uint8_t priority)
{
	std::map <uint8_t, std::map <uint8_t, uint8_t> >::iterator it;
	it = PriorityMap.find(rnti);
	if (it == PriorityMap.end())
	{
		// insert new rnti in the map
		std::map<uint8_t, uint8_t> tempMap;
		tempMap.insert (std::pair<uint8_t, uint8_t> (lcid, priority));
		PriorityMap.insert (std::pair <uint8_t, std::map<uint8_t, uint8_t > > (rnti, tempMap));

	}
	else
	{
		// check if LC exists already or not
		std::map <uint8_t, uint8_t> mapLC=it->second;
		std::map <uint8_t, uint8_t>::iterator itLC;
		itLC=mapLC.find(lcid);
		if (itLC==mapLC.end())
		{
			// LC doesn't exist in the map
			it->second.insert (std::pair<uint8_t, uint8_t> (lcid, priority));
		}
	}
	return;
}

void
NrV2XUeMac::DoAddLc (uint8_t lcId, uint32_t srcL2Id, uint32_t dstL2Id, NistLteUeCmacSapProvider::NistLogicalChannelConfig lcConfig, NistLteMacSapUser* msu)
{
	NS_LOG_FUNCTION (this << (uint32_t) lcId << srcL2Id << dstL2Id);
	SidelinkLcIdentifier sllcid;
	sllcid.lcId = lcId;
	sllcid.srcL2Id = srcL2Id;
	sllcid.dstL2Id = dstL2Id;

	NS_ASSERT_MSG (m_slLcInfoMap.find (sllcid) == m_slLcInfoMap.end (), "cannot add channel because LCID " << lcId << ", srcL2Id " << srcL2Id << ", dstL2Id " << dstL2Id << " is already present");

	NistLcInfo lcInfo;
	lcInfo.lcConfig = lcConfig;
	lcInfo.macSapUser = msu;
	m_slLcInfoMap[sllcid] = lcInfo;
}

void
NrV2XUeMac::DoRemoveLc (uint8_t lcId)
{
	NS_LOG_FUNCTION (this << " lcId" << lcId);
	NS_ASSERT_MSG (m_lcInfoMap.find (lcId) != m_lcInfoMap.end (), "could not find LCID " << lcId);
	m_lcInfoMap.erase (lcId);

	// added code to remove the LC from the LC priority map
	std::map <uint8_t, std::map <uint8_t, uint8_t> >::iterator it;
	it=PriorityMap.find(m_rnti);
	it->second.erase(lcId);
}

void
NrV2XUeMac::DoRemoveLc (uint8_t lcId, uint32_t srcL2Id, uint32_t dstL2Id)
{
	NS_LOG_FUNCTION (this << " lcId" << lcId << ", srcL2Id=" << srcL2Id << ", dstL2Id" << dstL2Id);
	//    NS_ASSERT_MSG (m_lcInfoMap.find (lcId) != m_lcInfoMap.end (), "could not find LCID " << lcId);
	//    m_lcInfoMap.erase (lcId);
}

void
NrV2XUeMac::DoReset ()
{
	NS_LOG_FUNCTION (this);
	std::map <uint8_t, NistLcInfo>::iterator it = m_lcInfoMap.begin ();
	while (it != m_lcInfoMap.end ())
	{
		// don't delete CCCH)
		if (it->first == 0)
		{
			++it;
		}
		else
		{
			// note: use of postfix operator preserves validity of iterator
			m_lcInfoMap.erase (it++);
		}
	}

	m_noRaResponseReceivedEvent.Cancel ();
	m_rachConfigured = false;
	m_freshUlBsr = false;
	m_ulBsrReceived.clear ();
}

void
NrV2XUeMac::DoAddSlTxPool (Ptr<SidelinkTxDiscResourcePool> pool)
{
  //NS_ASSERT_MSG (m_discTxPools.m_pool != NULL, "Cannot add discovery transmission pool for " << m_rnti << ". Pool already exist for destination");
  DiscPoolInfo info;
  info.m_pool = pool;
  info.m_npsdch = info.m_pool->GetNPsdch();
  info.m_currentDiscPeriod.frameNo = 0; //init to 0 to make it invalid
  info.m_currentDiscPeriod.subframeNo = 0; //init to 0 to make it invalid
  info.m_nextDiscPeriod = info.m_pool->GetNextDiscPeriod (m_frameNo, m_subframeNo);
  //adjust because scheduler starts with frame/subframe = 1
  info.m_nextDiscPeriod.frameNo++;
  info.m_nextDiscPeriod.subframeNo++;
  info.m_grant_received = false; 
  m_discTxPools = info;
}

void
NrV2XUeMac::DoRemoveSlTxPool ()
{
  m_discTxPools.m_pool = NULL;
}

void
NrV2XUeMac::DoSetSlRxPools (std::list<Ptr<SidelinkRxDiscResourcePool> > pools)
{
  m_discRxPools = pools;
}

void 
NrV2XUeMac::DoModifyDiscTxApps (std::list<uint32_t> apps)
{
  m_discTxApps = apps;
  m_cphySapProvider->AddDiscTxApps (apps);
}

void 
NrV2XUeMac::DoModifyDiscRxApps (std::list<uint32_t> apps)
{
  m_discRxApps = apps;
  m_cphySapProvider->AddDiscRxApps (apps);
}

void
NrV2XUeMac::DoAddSlTxPool (uint32_t dstL2Id, Ptr<SidelinkTxCommResourcePool> pool)
{
	std::map <uint32_t, PoolInfo >::iterator it;
	it = m_sidelinkTxPoolsMap.find (dstL2Id);
	NS_ASSERT_MSG (it == m_sidelinkTxPoolsMap.end (), "Cannot add sidelink transmission pool for " << dstL2Id << ". Pool already exist for destination");
	PoolInfo info;
	info.m_pool = pool;
	info.m_npscch = info.m_pool->GetNPscch();  // number of PSCCH available in the pool
	info.m_currentScPeriod.frameNo = 0; //init to 0 to make it invalid
	info.m_currentScPeriod.subframeNo = 0; //init to 0 to make it invalid
	info.m_nextScPeriod = info.m_pool->GetNextScPeriod (m_frameNo, m_subframeNo);
	//adjust because scheduler starts with frame/subframe = 1
	info.m_nextScPeriod.frameNo++;
	info.m_nextScPeriod.subframeNo++;
	info.m_grant_received = false;
        
        info.m_V2X_grant_received = false;
        info.m_V2X_grant_fresh = false;
         
	m_sidelinkTxPoolsMap.insert (std::pair<uint32_t, PoolInfo > (dstL2Id, info));
}

void
NrV2XUeMac::DoRemoveSlTxPool (uint32_t dstL2Id)
{
	std::map <uint32_t, PoolInfo >::iterator it;
	it = m_sidelinkTxPoolsMap.find (dstL2Id);
	NS_ASSERT_MSG (it != m_sidelinkTxPoolsMap.end (), "Cannot remove sidelink transmission pool for " << dstL2Id << ". Unknown destination");
	m_sidelinkTxPoolsMap.erase (dstL2Id);
}


void
NrV2XUeMac::DoSetSlRxPools (std::list<Ptr<SidelinkRxCommResourcePool> > pools)
{
	m_sidelinkRxPools = pools;
}

void
NrV2XUeMac::DoSetRnti (uint16_t rnti)
{
	NS_LOG_FUNCTION (this << rnti);
	NS_ASSERT_MSG (m_rnti == 0, "Cannot manually set RNTI if already configured");
	m_rnti = rnti;
}

void
NrV2XUeMac::DoReceivePhyPdu (Ptr<Packet> p)
{
  NS_LOG_FUNCTION (this);
  NistLteRadioBearerTag tag;
  p->RemovePacketTag (tag);
  if (tag.GetSourceL2Id () == 0)
  {
    if (tag.GetRnti () == m_rnti)
    {
      NS_LOG_INFO ("Received dowlink packet");
      //regular downlink packet
      // packet is for the current user
      std::map <uint8_t, NistLcInfo>::const_iterator it = m_lcInfoMap.find (tag.GetLcid ());
      if (it != m_lcInfoMap.end ())
      {
        it->second.macSapUser->ReceivePdu (p);
      }
      else
      {
        NS_LOG_WARN ("received packet with unknown lcid " << (uint32_t) tag.GetLcid ());
      }
    }
  }
  else
  {
    //sidelink packet. Perform L2 filtering
    NS_LOG_INFO ("Received sidelink packet");
    std::list <uint32_t>::iterator dstIt;
    bool found = false;
    for (dstIt = m_sidelinkDestinations.begin (); dstIt != m_sidelinkDestinations.end () ; dstIt++)
    {
      if ((*dstIt) == tag.GetDestinationL2Id ())
      {
        //the destination is a group we want to listen to
        SidelinkLcIdentifier identifier;
        identifier.lcId = tag.GetLcid ();
        identifier.srcL2Id = tag.GetSourceL2Id ();
        identifier.dstL2Id = tag.GetDestinationL2Id ();
        std::map <SidelinkLcIdentifier, NistLcInfo>::iterator it = m_slLcInfoMap.find (identifier);
	if (it == m_slLcInfoMap.end ())
	{
	  //notify RRC to setup bearer
	  m_cmacSapUser->NotifySidelinkReception (tag.GetLcid(), tag.GetSourceL2Id (), tag.GetDestinationL2Id ());
          //should be setup now
	  it = m_slLcInfoMap.find (identifier);
	  if (it == m_slLcInfoMap.end ())
	  {
	    NS_LOG_WARN ("Failure to setup sidelink radio bearer");
	  }
	}
        it->second.macSapUser->ReceivePdu (p);
        /* 
        std::ofstream errorFile;
        errorFile.open(m_outputPath + "tbRxFile.csv", std::ios_base::app);
        errorFile << m_rnti << "," << Simulator::Now().GetSeconds() << "\r\n";
        errorFile.close();
        */
	found = true;
	break;
      }
    }
    if (!found)
    {
      NS_LOG_INFO ("received packet with unknown destination " << tag.GetDestinationL2Id ());
    }
  }
//  std::cin.get();
}


void
NrV2XUeMac::DoReceiveNistLteControlMessage (Ptr<NistLteControlMessage> msg)
{
   //Useless
}

void
NrV2XUeMac::DoReceiveNistRrLteControlMessage (Ptr<NistLteControlMessage> msg)
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void
NrV2XUeMac::DoReceiveNistPFLteControlMessage (Ptr<NistLteControlMessage> msg)
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void
NrV2XUeMac::DoReceiveNistMTLteControlMessage (Ptr<NistLteControlMessage> msg)
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void
NrV2XUeMac::DoReceiveNistPrLteControlMessage (Ptr<NistLteControlMessage> msg)
{
   NS_LOG_FUNCTION (this);
   //Useless
}

void
NrV2XUeMac::RefreshHarqProcessesPacketBuffer (void)
{
	NS_LOG_FUNCTION (this);

	for (uint16_t i = 0; i < m_miUlHarqProcessesPacketTimer.size (); i++)
	{
		if (m_miUlHarqProcessesPacketTimer.at (i) == 0)
		{
			if (m_miUlHarqProcessesPacket.at (i)->GetSize () > 0)
			{
				// timer expired: drop packets in buffer for this process
				NS_LOG_INFO (this << " HARQ Proc Id " << i << " packets buffer expired");
				Ptr<PacketBurst> emptyPb = CreateObject <PacketBurst> ();
				m_miUlHarqProcessesPacket.at (i) = emptyPb;
			}
		}
		else
		{
			m_miUlHarqProcessesPacketTimer.at (i)--;
		}
	}
}


void
NrV2XUeMac::CopySubchannelsMap (std::map < uint16_t, std::vector < std::pair <double, double>>> inputMap)
{
  NS_LOG_FUNCTION(this);

  m_subchannelsMap = inputMap;

  NS_ASSERT_MSG(m_subchannelsMap.size() > 0, "Geo-based subchannels map is empty!");
}


void
NrV2XUeMac::PushNewRRIValue (uint16_t RRI)
{
  NS_LOG_FUNCTION(this);

  m_RRIvalues.push_back(RRI);

  NS_ASSERT_MSG(m_RRIvalues.size() < 16, "Maximum size of the RRI list is 16");

 /* NS_LOG_INFO("Printing RRI values");
  for (std::vector<uint16_t>::iterator RRIit = m_RRIvalues.begin(); RRIit != m_RRIvalues.end(); RRIit++)
    NS_LOG_INFO("Adding RRI = " << *RRIit);*/

}


std::map<uint16_t, NrV2XUeMac::V2XSchedulingInfo> 
NrV2XUeMac::UnimoreSortSelections (V2XSchedulingInfo Selection1, V2XSchedulingInfo Selection2, uint32_t maxDiffSlots)
{
   NS_LOG_FUNCTION(this);
   NS_LOG_INFO("First selection is at SF(" << Selection1.m_nextReservedFrame << "," << Selection1.m_nextReservedSubframe << "), second selection is at SF(" 
   << Selection2.m_nextReservedFrame << "," << Selection2.m_nextReservedSubframe << ")");

   std::map<uint16_t, V2XSchedulingInfo> sortedGrantsMap;

   if (Selection1.m_nextReservedFrame == Selection2.m_nextReservedFrame)       
   {
     if (Selection1.m_nextReservedSubframe <= Selection2.m_nextReservedSubframe)
     {
       NS_LOG_DEBUG("First selection is initial");
       sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, Selection1));
       sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (2, Selection2));
     }
     else
     {
       NS_LOG_DEBUG("Second selection is initial");
       sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, Selection2));
       sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (2, Selection1));
     }
   }
   else
   {
     if ((uint32_t) abs((int)Selection1.m_nextReservedFrame - (int)Selection2.m_nextReservedFrame) > maxDiffSlots)
     {
       if (Selection1.m_nextReservedFrame > Selection2.m_nextReservedFrame)
       {
         NS_LOG_DEBUG("First selection is initial");
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, Selection1));
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (2, Selection2));
       }
       else
       {
         NS_LOG_DEBUG("Second selection is initial");
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, Selection2));
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (2, Selection1));
       }
     }
     else
     {
       if (Selection1.m_nextReservedFrame > Selection2.m_nextReservedFrame)
       {
         NS_LOG_DEBUG("Second selection is initial");
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, Selection2));
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (2, Selection1));
       }
       else
       {
         NS_LOG_DEBUG("First selection is initial");
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, Selection1));
         sortedGrantsMap.insert(std::pair<uint16_t, V2XSchedulingInfo> (2, Selection2));
       }
     }
   }

   return sortedGrantsMap;
}


SidelinkCommResourcePool::SubframeInfo 
NrV2XUeMac::ComputeReEvaluationFrame(uint32_t frameNo, uint32_t subframeNo)
{
   // Re-evaluation mechanism
   uint16_t T_3_slots = GetTproc1 (m_numerologyIndex);
   SidelinkCommResourcePool::SubframeInfo ReEvaluationFrame;

   if (subframeNo <= (T_3_slots % 10) )
   {
     ReEvaluationFrame.subframeNo = 10 + subframeNo - (T_3_slots % 10);
     if (frameNo <= (T_3_slots/10 +1))                                       
    // if (V2XGrant.m_nextReservedFrame == 1)
       ReEvaluationFrame.frameNo = 1024 + frameNo - T_3_slots/10-1;
     else
       ReEvaluationFrame.frameNo = frameNo - T_3_slots/10 -1;
   }
   else
   {
     ReEvaluationFrame.subframeNo = subframeNo - (T_3_slots % 10);
     ReEvaluationFrame.frameNo = frameNo - T_3_slots/10;
   }
  return ReEvaluationFrame;
}


double
NrV2XUeMac::GetAdaptiveRri (void) const
{
  return m_adaptiveReservation ? m_adaptiveRri : 0.0;
}


double
NrV2XUeMac::SensedFreeRatio (SidelinkCommResourcePool::SubframeInfo currentSF) const
{
  const uint32_t subchannels = std::floor (m_BW_RBs / m_nsubCHsize);
  const uint32_t windowSlots = m_adaptiveWindow / m_slotDuration;
  uint32_t busy = 0;
  std::map <uint16_t, std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> > >::const_iterator sensedIt;
  for (sensedIt = m_sensedReservedCSRMap.begin (); sensedIt != m_sensedReservedCSRMap.end (); sensedIt++)
  {
    std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> >::const_iterator slotIt;
    for (slotIt = sensedIt->second.begin (); slotIt != sensedIt->second.end (); slotIt++)
    {
      if (SubtractFrames (currentSF.frameNo, slotIt->first.frameNo, currentSF.subframeNo, slotIt->first.subframeNo) >= windowSlots)
        continue;
      // A re-transmission announcement describes a future slot, its own slot has an entry of its own
      for (std::vector<ReservedCSR>::const_iterator resIt = slotIt->second.begin (); resIt != slotIt->second.end (); resIt++)
      {
        if (!resIt->isReTx)
        {
          busy++;
          break;
        }
      }
    }
  }
  return std::max (0.0, 1.0 - (double) busy / (subchannels * windowSlots));
}


void
NrV2XUeMac::UpdateAdaptiveReservation (SidelinkCommResourcePool::SubframeInfo currentSF, double rri)
{
  std::map<uint32_t, double> heard; // the latest RRI of each neighbour
  std::map <uint16_t, std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> > >::const_iterator sensedIt;
  for (sensedIt = m_sensedReservedCSRMap.begin (); sensedIt != m_sensedReservedCSRMap.end (); sensedIt++)
  {
    std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> >::const_iterator slotIt;
    for (slotIt = sensedIt->second.begin (); slotIt != sensedIt->second.end (); slotIt++)
    {
      for (std::vector<ReservedCSR>::const_iterator resIt = slotIt->second.begin (); resIt != slotIt->second.end (); resIt++)
      {
        // In a re-transmission entry the RRI field holds the offset to that transmission
        if (!resIt->isReTx && resIt->nodeId != m_rnti && resIt->RRI > 0)
          heard[resIt->nodeId] = resIt->RRI;
      }
    }
  }
  std::vector<double> neighbourRris;
  for (std::map<uint32_t, double>::const_iterator it = heard.begin (); it != heard.end (); it++)
    neighbourRris.push_back (it->second);

  NrV2XAdaptiveReservation::Parameters parameters;
  parameters.rriMin = m_adaptiveRriMin;
  parameters.rriMax = m_adaptiveRriMax;
  parameters.rriDelta = m_adaptiveRriDelta;
  parameters.freeLow = m_adaptiveFreeLow;
  parameters.freeHigh = m_adaptiveFreeHigh;
  m_adaptive.Configure (parameters);

  m_adaptiveRri = m_adaptive.Update (rri, SensedFreeRatio (currentSF), neighbourRris);
  m_keepProbability = m_adaptive.GetKeepProbability ();

  // Step 1 projects past transmissions over the listed RRIs, so the new one has to be there
  if (std::find (m_RRIvalues.begin (), m_RRIvalues.end (), (uint16_t) m_adaptiveRri) == m_RRIvalues.end ())
    PushNewRRIValue (m_adaptiveRri);
}


NrV2XUeMac::V2XSidelinkGrant 
NrV2XUeMac::V2XSelectResources (uint32_t frameNo, uint32_t subframeNo, double pdb, double p_rsvp, uint8_t v2xMessageType, uint8_t v2xTrafficType, uint16_t ReselectionCounter, uint16_t PacketSize, uint16_t ReservationSize, reselectionTrigger V2Xtrigger)
{        
   NS_LOG_FUNCTION(this);
         
   V2XSidelinkGrant V2XGrant;

   // The selection and sensing windows of this implementation are bounded by
   // m_maxPDB (110 ms). A configured PDB at or above that (the 500 ms of the
   // negotiation termination/cancellation legs) is capped for resource
   // selection only: the packet's real PDB is only longer, so nothing that
   // would have met it is dropped or rescheduled late because of the cap.
   if (pdb >= m_maxPDB)
     {
       NS_LOG_WARN ("V2XSelectResources: capping selection PDB " << pdb << " ms down to " << (m_maxPDB - 1) << " ms");
       pdb = m_maxPDB - 1;
     }


//   NS_LOG_UNCOND("PDB " << pdb << " node " << m_rnti);
//   std::cin.get();

   frameNo --;
   subframeNo --; 

   std::vector<uint16_t>::iterator RRIit;
   RRIit = find(m_RRIvalues.begin(), m_RRIvalues.end(), p_rsvp);
   NS_ASSERT_MSG(RRIit != m_RRIvalues.end(), "RRI not included in the list of allowed RRI values");
//   NS_LOG_UNCOND(*RRIit);

//   NS_ASSERT_MSG(ReservationSize >= PacketSize, "Reservation size must be larger than the packet size (in bytes)"); //Remove for size reselections
   NS_ASSERT_MSG(pdb <= p_rsvp, "Packet Delay Budget (PDB) must be lower or equal than the reservation period");

   V2XGrant.m_mcs = m_slGrantMcs;
   V2XGrant.m_RRI = p_rsvp;

   if (m_adaptiveReservation)
   {
     if ((m_adaptiveRri == 0.0) || (V2Xtrigger == COUNTER))
     {
       SidelinkCommResourcePool::SubframeInfo nowSF;
       nowSF.frameNo = frameNo;
       nowSF.subframeNo = subframeNo;
       UpdateAdaptiveReservation (nowSF, (m_adaptiveRri == 0.0) ? p_rsvp : m_adaptiveRri);
     }
     V2XGrant.m_RRI = m_adaptiveRri;
     pdb = std::min (pdb, V2XGrant.m_RRI); // the next packet comes one RRI later
   }

           
   if (ReselectionCounter == 0)
   {
     NS_ASSERT_MSG(false, "Reselection counter = 0, check the CAM trace! Node ID " << m_rnti);
   }
   if (p_rsvp == 0)
   {
     NS_ASSERT_MSG(false, "Reservation period = 0, check the CAM trace! Node ID " << m_rnti);
   }

   
   // Assigning the reselection counter value        
   if (ReselectionCounter == 10000)
   { 
     V2XGrant.m_Cresel = GetCresel (V2XGrant.m_RRI);                    
   }
   else
     V2XGrant.m_Cresel = ReselectionCounter;

   if (m_mixedTraffic)
   { 
     if ((m_AdaptiveScheduling) && (v2xTrafficType == 0x01))
       V2XGrant.m_Cresel = 1;     
     else if (m_dynamicScheduling) 
       V2XGrant.m_Cresel = 1;     
   }
   else
   {
     if (m_dynamicScheduling)
       V2XGrant.m_Cresel = 1;
   }


   // Re-evaluations paper review
   if (m_legacyEvenUeOneShot && (m_rnti % 2 == 0))
       V2XGrant.m_Cresel = 1;     

   SidelinkCommResourcePool::SubframeInfo currentSF;
   currentSF.frameNo = frameNo;
   currentSF.subframeNo = subframeNo;

   NS_LOG_INFO("Resource Reselection Requested Now: SF(" <<  currentSF.frameNo << "," << currentSF.subframeNo <<  "), Time: " << Simulator::Now ().GetSeconds () << "s, estimated SF(" 
   << SimulatorTimeToSubframe (Simulator::Now (), m_slotDuration).frameNo << "," << SimulatorTimeToSubframe (Simulator::Now (), m_slotDuration).subframeNo << ")");

   uint16_t nsubCHsize = m_nsubCHsize; // [RB]
   //uint16_t startRBSubchannel = 0;
   uint16_t NSubCh; //the total number of subchannels
   NSubCh = std::floor(m_BW_RBs / nsubCHsize);  
   uint16_t L_SubCh = m_L_SubCh, L_RBs; // the number of subchannels for the reservation
    	 
   uint32_t AdjustedPacketSize, AdjustedReservationSize;  
   AdjustedPacketSize = m_NRamc->GetSlSubchAndTbSizeFromMcs (PacketSize, V2XGrant.m_mcs , m_nsubCHsize, m_BW_RBs, &L_SubCh, &L_RBs) / 8;
   L_SubCh/= m_nsubCHsize;
   NS_LOG_DEBUG("Reserving resources for packet size: " << PacketSize << " B, adjusted to " << AdjustedPacketSize << " B, required RBs = " << L_RBs << ", required subchannels " << L_SubCh);

   // A reservation smaller than the packet would be followed by a size reselection in every slot
   ReservationSize = std::max (ReservationSize, PacketSize);
   AdjustedReservationSize = m_NRamc->GetSlSubchAndTbSizeFromMcs (ReservationSize, V2XGrant.m_mcs , m_nsubCHsize, m_BW_RBs, &L_SubCh, &L_RBs) / 8;
   L_SubCh/= m_nsubCHsize;
   NS_LOG_DEBUG("Actual reservation size is: " << ReservationSize << " B, adjusted to " << AdjustedReservationSize << " B, required RBs = " << L_RBs << ", required subchannels " << L_SubCh);

//   uint16_t N_CSR_per_SF = NSubCh - L_SubCh + 1;
   NS_LOG_INFO("N_CSR_per_SF: " << (int) NSubCh - L_SubCh + 1);
 //  uint16_t T_1 = 4; // should be T1 = 4 (see 3GPP)
   double T_2 = pdb - m_slotDuration; 
//   uint16_t T_1_slots = T_1/m_slotDuration;
   uint32_t T_2_slots = T_2/m_slotDuration;

   // these values should be converted in slot values, now they rely on the assumption: subframe length = 1 ms
 //  uint16_t nbRb_Pssch = L_SubCh*nsubCHsize - 2; //FIXME: this applies to the adjacent situation only (Mode 4)
   uint16_t nbRb_Pssch = L_SubCh*nsubCHsize ; //FIXME: Mode 2 PSSCH
   uint16_t nbRb_Pscch = nsubCHsize ; //FIXME: Mode 2 PSCCH (Occupy only the first subchannel)

   Ptr<UniformRandomVariable> uniformRnd = CreateObject<UniformRandomVariable> ();
                      
   // Second Option to build the list
   std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Sa, L1;
   std::vector<CandidateCSRl2> finalL2; 
   uint32_t iterationsCounter = 0;
   double psschThresh = m_rsrpThreshold;



   Sa = SelectionWindow (currentSF, T_2_slots, NSubCh - L_SubCh + 1);

   NS_LOG_DEBUG("Initial list Sa size: " << ComputeResidualCSRs (Sa) );

   NS_LOG_DEBUG("Saving initial Sa");
   if (m_rnti == m_debugNode)
   {
     std::ofstream SaFileAlert;
     SaFileAlert.open (m_outputPath + "SafileAlert.txt", std::ios_base::app);
     SaFileAlert << "-----Initial Sa------ At time " << Simulator::Now().GetSeconds() << ", UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Residual resources " << ComputeResidualCSRs (Sa) << " ----------" << std::endl;
     for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator SaIt = Sa.begin(); SaIt != Sa.end(); SaIt++)
     {
       for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = SaIt->second.begin(); FrameIT != SaIt->second.end(); FrameIT++)
         SaFileAlert << "CSR index " << SaIt->first << " Frame " << FrameIT->frameNo << " subframe " << FrameIT->subframeNo << std::endl;
     }
     SaFileAlert.close ();
   }

   uint32_t nCSRinitial = ComputeResidualCSRs (Sa);
   uint32_t nCSRpastTx, nCSRfinal;

   // Print the list of CSRs (Sa)
  /* NS_LOG_DEBUG("Printing the initial list Sa of candidate resources");
     UnimorePrintCSR(Sa);*/

//   if (m_rnti == m_debugNode)
//     std::cin.get();

   if (!m_randomSelection)
   {    
     L1 = Mode2Step1 (Sa, currentSF, V2XGrant, T_2, NSubCh, L_SubCh, &iterationsCounter, &psschThresh, &nCSRpastTx, false);
   }
   else
   {
     //In case of random selection, L1 is filled with all CSRs
     NS_FATAL_ERROR("Random selection is not implemented!");
  //   L1 = Sa; // Already assigned
   }
//   std::cin.get();
   nCSRfinal = ComputeResidualCSRs (L1);

   NS_LOG_INFO("Initial list size = " << nCSRinitial << ". After removing past Tx = " << nCSRpastTx << ". After removing reservations = " << nCSRfinal);

   if (m_List2Enabled)
   {
     NS_ASSERT_MSG(false, "List L2 is temporarily not available");
   }
   else
   {
     std::vector<CandidateCSRl2> L2EquivalentVector;
     CandidateCSRl2 FinalL2tmpItem;
     for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator L1it = L1.begin(); L1it != L1.end(); L1it++)
     {
       //  NS_LOG_DEBUG("CSR index " << L1it->first);
       for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = L1it->second.begin(); FrameIT != L1it->second.end(); FrameIT++)
       {
         FinalL2tmpItem.CSRIndex = L1it->first;
         FinalL2tmpItem.subframe = (*FrameIT);
         FinalL2tmpItem.rssi = 0;
         finalL2.push_back (FinalL2tmpItem);
       }
       //   NS_LOG_DEBUG("Frame " << FrameIT->frameNo << " subframe " << FrameIT->subframeNo);
     }

     if (m_rnti == m_debugNode)
     {
       std::ofstream L2fileAlert;
       L2fileAlert.open (m_outputPath + "L2fileAlert.txt", std::ios_base::app);
       L2fileAlert << "At " << Simulator::Now ().GetSeconds () << " SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Final L2 size: " << finalL2.size () << ", L1 size: " << nCSRfinal << ", target L2 size: " << nCSRfinal << "\r\n" << "\r\n";
       std::vector<CandidateCSRl2>::iterator L2ItDebug;
       for (L2ItDebug = finalL2.begin (); L2ItDebug != finalL2.end (); L2ItDebug++)
       {
         L2fileAlert << "CSRindex: " << (int) (*L2ItDebug).CSRIndex << ", SF(" <<  (*L2ItDebug).subframe.frameNo << "," << (*L2ItDebug).subframe.subframeNo << "), RSSI: " <<  (*L2ItDebug).rssi << " mW" << "\r\n";
      //       NS_LOG_DEBUG("CSRindex: " << (int) (*L2ItDebug).CSRIndex << ", SF(" <<  (*L2ItDebug).subframe.frameNo << "," << (*L2ItDebug).subframe.subframeNo << "), RSSI: " <<  (*L2ItDebug).rssi << " mW");
       }
       L2fileAlert.close ();
    //      std::cin.get();
     }  

   }
  
   uint16_t firstSelectedCSR;
   SidelinkCommResourcePool::SubframeInfo firstSelectedSF;

   uint16_t secondSelectedCSR;
   SidelinkCommResourcePool::SubframeInfo secondSelectedSF;

   if (m_randomSelection)  
   { 
     NS_FATAL_ERROR("Random selection not implemented");
   }
   else // if list L2 Enabled
   {
     Ptr<UniformRandomVariable> selectFromL2 = CreateObject<UniformRandomVariable> ();
     CandidateCSRl2 FirstSelectedResource = finalL2[selectFromL2 -> GetInteger (0, finalL2.size () - 1)];

     firstSelectedCSR = FirstSelectedResource.CSRIndex;
     firstSelectedSF = FirstSelectedResource.subframe;

     if ((m_dynamicScheduling) && (m_FreqReuse))
     {
       NS_LOG_DEBUG("Frequency-reuse scheduling is enabled");
       NodeContainer GlobalContainer = NodeContainer::GetGlobal();
       Ptr<Node> Node;
       Vector posNode;
       Ptr<MobilityModel> mobNode;
       for (NodeContainer::Iterator L = GlobalContainer.Begin(); L != GlobalContainer.End(); ++L) 
       {
         Node = *L;
         if (Node->GetId() == m_rnti)
         {
           mobNode = Node->GetObject<MobilityModel>();
           break;
         }
       }  
       posNode = mobNode->GetPosition();
       NS_LOG_DEBUG("Node " << m_rnti << " at X = " << posNode.x << " meters");

       for (std::map < uint16_t, std::vector < std::pair <double, double>>>::iterator mapIT = m_subchannelsMap.begin(); mapIT != m_subchannelsMap.end(); mapIT++)
       {
         std::vector < std::pair <double, double>> GeoCellsVector = mapIT->second;
         for(std::vector < std::pair <double, double>>::iterator GeoCellsIT = GeoCellsVector.begin(); GeoCellsIT != GeoCellsVector.end(); GeoCellsIT++)
         {
           if ((posNode.x >= GeoCellsIT->first) && (posNode.x < GeoCellsIT->second))
             firstSelectedCSR = mapIT->first;
         }
       }
       
       firstSelectedSF.frameNo = frameNo;
       firstSelectedSF.subframeNo = subframeNo + 1;
       if (firstSelectedSF.subframeNo > 9)
       {
         firstSelectedSF.subframeNo = firstSelectedSF.subframeNo % 10;
         firstSelectedSF.frameNo++;
       }
       firstSelectedSF.frameNo = firstSelectedSF.frameNo % 1024;

     } // end      if ((m_dynamicScheduling) && (m_FreqReuse))

     NS_LOG_DEBUG("Now: UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Selected CSR index " << firstSelectedCSR << " at SF(" << firstSelectedSF.frameNo << "," << firstSelectedSF.subframeNo << "). Adjusted to SF(" << firstSelectedSF.frameNo+1 << "," << firstSelectedSF.subframeNo+1 << ")");

     V2XGrant.m_TxNumber = 1;
     V2XGrant.m_TxIndex = 1;

     V2XSchedulingInfo firstSelection, secondSelection;
     firstSelection.m_rbLenPssch = nbRb_Pssch;
     firstSelection.m_rbLenPscch = nbRb_Pscch;
     firstSelection.m_nextReservedSubframe = firstSelectedSF.subframeNo+1;
     firstSelection.m_nextReservedFrame = firstSelectedSF.frameNo+1;
     firstSelection.m_rbStartPscch = firstSelectedCSR * nsubCHsize; // (Mode 2)
     firstSelection.m_rbStartPssch = firstSelectedCSR * nsubCHsize; // (Mode 2)

     SidelinkCommResourcePool::SubframeInfo firstReEvaluationSF = ComputeReEvaluationFrame(firstSelection.m_nextReservedFrame, firstSelection.m_nextReservedSubframe);
     firstSelection.m_ReEvaluationFrame = firstReEvaluationSF.frameNo;
     firstSelection.m_ReEvaluationSubframe = firstReEvaluationSF.subframeNo;
     firstSelection.m_EnableReEvaluation = true;
     firstSelection.m_SelectionTrigger = V2Xtrigger;
     firstSelection.m_announced = false;

     uint16_t txPerTb = TransmissionsPerTb ();
     if (txPerTb > 2)
     {
       // Two blind retransmissions: the general path. One retransmission keeps the code below
       V2XGrant.m_grantTransmissions = SelectExtraTransmissions (finalL2, firstSelection, firstSelectedSF, txPerTb, currentSF,
                                                                 nbRb_Pssch, nbRb_Pscch, V2Xtrigger);
       V2XGrant.m_TxNumber = V2XGrant.m_grantTransmissions.size ();
     }
     else if (txPerTb == 2)
     {

/*       NS_LOG_DEBUG ("Re-transmissions enabled! Selecting another SSR");
       for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
       {
         NS_LOG_DEBUG("CSRindex: " << (int) L2It->CSRIndex << ", SF(" <<  L2It->subframe.frameNo << "," << L2It->subframe.subframeNo << "), RSSI: " <<  L2It->rssi << " mW");
       }
       std::cin.get();*/
       std::vector<CandidateCSRl2> CandidateList_ReTx; 
       for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
       {
         if (!(L2It->subframe == FirstSelectedResource.subframe) && EvaluateSlotsDifference(firstSelectedSF, L2It->subframe, m_maxPDB/m_slotDuration) < 32)
           CandidateList_ReTx.push_back(*L2It);
       }

/*       NS_LOG_DEBUG("Print the new list of candidate resources");
       for (std::vector<CandidateCSRl2>::iterator L2It = CandidateList_ReTx.begin (); L2It != CandidateList_ReTx.end (); L2It++)
       {
         NS_LOG_DEBUG("CSRindex: " << (int) L2It->CSRIndex << ", SF(" <<  L2It->subframe.frameNo << "," << L2It->subframe.subframeNo << "), RSSI: " <<  L2It->rssi << " mW");
       }
       std::cin.get();*/

//       NS_ASSERT_MSG(CandidateList_ReTx.size() != 0, "Candidate resources list for re-transmissions is empty");

       bool enableSecondReEvaluation;
       if (CandidateList_ReTx.size() == 0) 
       { 
         NS_LOG_INFO("There are no candidate resources within 32 slots, building a new list");
         enableSecondReEvaluation =  true;
         CandidateList_ReTx.clear();
         for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
         {
           if (!(L2It->subframe == FirstSelectedResource.subframe))
              CandidateList_ReTx.push_back(*L2It);
         }
       }
       else
       {
         enableSecondReEvaluation = false;
       }

       if (CandidateList_ReTx.size() != 0)
       { 
         NS_LOG_INFO("There are enough resources for selecting a re-transmission");
         V2XGrant.m_TxNumber += 1;

         CandidateCSRl2 SecondSelectedResource = CandidateList_ReTx[selectFromL2 -> GetInteger (0, CandidateList_ReTx.size () - 1)];
         secondSelectedCSR = SecondSelectedResource.CSRIndex;
         secondSelectedSF = SecondSelectedResource.subframe;

         NS_LOG_DEBUG("Now: UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Selected CSR index " << secondSelectedCSR << " at SF(" << secondSelectedSF.frameNo << "," << secondSelectedSF.subframeNo << "). Adjusted to SF(" << secondSelectedSF.frameNo+1 << "," << secondSelectedSF.subframeNo+1 << ")");

         NS_ASSERT_MSG(!(firstSelectedSF.frameNo == secondSelectedSF.frameNo && firstSelectedSF.subframeNo == secondSelectedSF.subframeNo ), "First and second selection should be on different slots");  

         secondSelection.m_rbLenPssch = nbRb_Pssch;
         secondSelection.m_rbLenPscch = nbRb_Pscch;
         secondSelection.m_nextReservedSubframe = secondSelectedSF.subframeNo+1;
         secondSelection.m_nextReservedFrame = secondSelectedSF.frameNo+1;
         secondSelection.m_rbStartPscch = secondSelectedCSR * nsubCHsize; // (Mode 2)
         secondSelection.m_rbStartPssch = secondSelectedCSR * nsubCHsize; // (Mode 2)
      
         SidelinkCommResourcePool::SubframeInfo secondReEvaluationSF = ComputeReEvaluationFrame(secondSelection.m_nextReservedFrame, secondSelection.m_nextReservedSubframe);
         secondSelection.m_ReEvaluationFrame = secondReEvaluationSF.frameNo;
         secondSelection.m_ReEvaluationSubframe = secondReEvaluationSF.subframeNo;
         secondSelection.m_EnableReEvaluation = true;
         secondSelection.m_SelectionTrigger = V2Xtrigger;
         secondSelection.m_announced = false;

         NS_LOG_INFO("Slots difference = " << EvaluateSlotsDifference(firstSelectedSF, secondSelectedSF, m_maxPDB/m_slotDuration));
        
         V2XGrant.m_grantTransmissions = UnimoreSortSelections(firstSelection, secondSelection, m_maxPDB/m_slotDuration); //Sort the two grants

         if (!enableSecondReEvaluation)
           V2XGrant.m_grantTransmissions[2].m_EnableReEvaluation = false;
       }
       else
       {
         NS_LOG_INFO("Not enough resources for selecting a re-transmission");
         V2XGrant.m_grantTransmissions.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, firstSelection));
         NS_ASSERT_MSG(false, "Not enough resources for selecting a re-transmission");
       }
     }
     else
     {
       V2XGrant.m_grantTransmissions.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, firstSelection));
     }

     //Fake grants to force collisions
    /* if (m_rnti == 1)
     {
       firstSelectedCSR = 0;
       firstSelectedSF = {110,7};
     }     */
    /* if ((m_rnti == 2) && (frameNo <130))
     {
       firstSelectedCSR = 0;
       firstSelectedSF = {130,8};
     }
     if ((m_rnti == 3) && (frameNo <130))
     {
       firstSelectedCSR = 0;
       firstSelectedSF = {130,8};
     } */
    /* if (m_rnti == 4)
     {
       firstSelectedCSR = 2;
       firstSelectedSF = {20,5};
     }*/

   } // end else " if (m_randomSelection) "

   V2XGrant.m_tbSize = 0; //computed later

   /* std::ofstream selectedFile;
   selectedFile.open(m_outputPath + "selectedFile.txt", std::ios_base::app);
   selectedFile << "Now true: SF(" << currentSF.frameNo+1 << "," << currentSF.subframeNo+1 << ", Selected true: SF(" << V2XGrant.m_nextReservedFrame << "," << V2XGrant.m_nextReservedSubframe << ")" << "\r\n";
   selectedFile.close (); */
   if (m_randomSelection)
   { 
     NS_FATAL_ERROR("Random selection not yet implemented");
   } 
   else 
   {
 //    V2XGrant.m_rbLenPscch = 2; //fixed and standardized (Mode 4)
 //    V2XGrant.m_rbStartPscch = firstSelectedCSR * nsubCHsize; // (Mode 4)
  //   V2XGrant.m_rbStartPscch = firstSelectedCSR * nsubCHsize; // (Mode 2)
   //  V2XGrant.m_rbStartPssch = firstSelectedCSR * nsubCHsize; // (Mode 2)
   }

 //  SidelinkCommResourcePool::SubframeInfo ReEvaluationSF = ComputeReEvaluationFrame(V2XGrant.m_nextReservedFrame, V2XGrant.m_nextReservedSubframe);
 //  V2XGrant.m_ReEvaluationFrame = ReEvaluationSF.frameNo;
 //  V2XGrant.m_ReEvaluationSubframe = ReEvaluationSF.subframeNo;

//   V2XGrant.m_EnableReEvaluation = true;
//   V2XGrant.m_SelectionTrigger = V2Xtrigger;

   NS_LOG_DEBUG(Simulator::Now ().GetSeconds () << " UE " << m_rnti << " selected " << V2XGrant.m_grantTransmissions.size() << " resource(s) with Cresel " << V2XGrant.m_Cresel);
   for (std::map<uint16_t, V2XSchedulingInfo>::iterator grantsIT = V2XGrant.m_grantTransmissions.begin(); grantsIT != V2XGrant.m_grantTransmissions.end(); grantsIT++)
   {
     NS_LOG_DEBUG("Selection " << grantsIT->first << " at SF(" << grantsIT->second.m_nextReservedFrame << "," << grantsIT->second.m_nextReservedSubframe << "), rbStart (PSSCH and PSCCH) " 
     << grantsIT->second.m_rbStartPssch << ", rbLen (PSCCH) " << grantsIT->second.m_rbLenPscch << ", rbLen (PSSCH) " << grantsIT->second.m_rbLenPssch << ". Re-evaluation enabled? " << grantsIT->second.m_EnableReEvaluation
     << " at SF(" << grantsIT->second.m_ReEvaluationFrame << "," << grantsIT->second.m_ReEvaluationSubframe << ")");
   }

   UeSelectionInfo tmp;
   tmp.selGrant = V2XGrant;
   tmp.RSRPthresh = psschThresh-3;
   tmp.iterations = iterationsCounter;
   tmp.time = Simulator::Now ().GetSeconds();
   tmp.selFrame.frameNo = currentSF.frameNo;
   tmp.selFrame.subframeNo = currentSF.subframeNo;
   tmp.nodeId = m_rnti;
   tmp.nCSRfinal = nCSRfinal;
   tmp.nCSRpastTx = nCSRpastTx;
   tmp.nCSRinitial = nCSRinitial;
   tmp.pdb = pdb;

   tmp.priority = m_txPriority;
   NrV2XUeMac::SelectedGrants.push_back(tmp);

   if (Simulator::Now ().GetSeconds() - NrV2XUeMac::prevPrintTime_selection > m_savingPeriod)
   {
     NrV2XUeMac::prevPrintTime_selection = Simulator::Now ().GetSeconds();
     std::ofstream SSPSlog;
     SSPSlog.open (m_outputPath + "SSPSlog.txt", std::ios_base::app);
     for(std::vector<UeSelectionInfo>::iterator selIT = NrV2XUeMac::SelectedGrants.begin(); selIT != NrV2XUeMac::SelectedGrants.end(); selIT++)
     {
       for (std::map<uint16_t, V2XSchedulingInfo>::iterator grantsIT =  selIT->selGrant.m_grantTransmissions.begin(); grantsIT !=  selIT->selGrant.m_grantTransmissions.end(); grantsIT++) 
       { 
       SSPSlog << selIT->nodeId << "," << selIT->time << "," << selIT->selFrame.frameNo+1 << "," << selIT->selFrame.subframeNo+1 << "," << selIT->iterations << "," << selIT->RSRPthresh << "," 
       << selIT->nCSRfinal << "," << selIT->nCSRpastTx << "," << selIT->nCSRinitial << "," << selIT->selGrant.m_Cresel << "," << selIT->selGrant.m_RRI << "," << (int)selIT->selGrant.m_RRI/m_slotDuration << ","
       << selIT->pdb << "," << selIT->selGrant.m_grantTransmissions.size() << "," << grantsIT->first << "," << grantsIT->second.m_SelectionTrigger << "," << grantsIT->second.m_nextReservedFrame << "," 
       << grantsIT->second.m_nextReservedSubframe << "," << grantsIT->second.m_rbStartPssch << "," << grantsIT->second.m_rbLenPssch << "," << grantsIT->second.m_EnableReEvaluation << "," 
       << grantsIT->second.m_ReEvaluationFrame << "," << grantsIT->second.m_ReEvaluationSubframe << "," << (int) selIT->priority << "\n";
       }
     }
     SSPSlog.close();

     /*std::ofstream SSPSlogEXT;
     SSPSlogEXT.open (m_outputPath + "SSPSlog_EXT.txt", std::ios_base::app);
     for(std::vector<UeSelectionInfo>::iterator selIT = NrV2XUeMac::SelectedGrants.begin(); selIT != NrV2XUeMac::SelectedGrants.end(); selIT++)
     {
       SSPSlogEXT << "UE " << selIT->nodeId << ": at time " << selIT->time << ", SF(" << selIT->selFrame.frameNo+1 << "," <<  selIT->selFrame.subframeNo+1 << "), Number of iterations: " << selIT->iterations << ", PSSCH Threshold = " 
       << selIT->RSRPthresh << " dBm, final L1 size = " << selIT->nCSRfinal << ", partial L1 size = " << selIT->nCSRpastTx << ", total CSRs: " << selIT->nCSRinitial << ", Cresel: " << selIT->selGrant.m_Cresel << ", RRI[ms]: " << selIT->selGrant.m_RRI << ", RRI[slots] " 
       << (int)selIT->selGrant.m_RRI/m_slotDuration << ", PDB = " << selIT->pdb << " ms, number of transmissions " << selIT->selGrant.m_grantTransmissions.size() << "\n";
       for (std::map<uint16_t, V2XSchedulingInfo>::iterator grantsIT =  selIT->selGrant.m_grantTransmissions.begin(); grantsIT !=  selIT->selGrant.m_grantTransmissions.end(); grantsIT++) 
       { 
         SSPSlogEXT << "--- Index " << grantsIT->first << ": ";
         if (grantsIT->second.m_SelectionTrigger == COUNTER)
           SSPSlogEXT << "Counter reselection";
         else if (grantsIT->second.m_SelectionTrigger == LATENCYandSIZE)
           SSPSlogEXT << "Latency and size reselection";
         else if (grantsIT->second.m_SelectionTrigger == LATENCY)
           SSPSlogEXT << "Latency reselection";
         else if (grantsIT->second.m_SelectionTrigger == SIZE)
           SSPSlogEXT << "Size reselection";
         else
           SSPSlogEXT << "Re-evaluation";
         SSPSlogEXT << ", Next SF(" << grantsIT->second.m_nextReservedFrame << "," << grantsIT->second.m_nextReservedSubframe << ") from " << grantsIT->second.m_rbStartPssch << " for " 
         << grantsIT->second.m_rbLenPssch << " RBs, ReEvaluation enabled ? " << grantsIT->second.m_EnableReEvaluation << " at SF(" << grantsIT->second.m_ReEvaluationFrame << "," << grantsIT->second.m_ReEvaluationSubframe << ")" << "\n";
       }
     }
     SSPSlogEXT.close(); */

     NrV2XUeMac::SelectedGrants.clear();
   }

//   if (m_rnti == m_debugNode)
//   std::cin.get();

   return V2XGrant;
}


std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo>>
NrV2XUeMac::SelectionWindow (SidelinkCommResourcePool::SubframeInfo currentSF, uint32_t T_2_slots, uint16_t N_CSR_per_SF)
{
   NS_LOG_FUNCTION(this);
 
   std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Sa;
   // Build list Sa, containing all candidate resources

  // uint32_t T_1_slots = GetTproc1 (m_numerologyIndex);
   uint32_t T_1_slots = 2;
  
   NS_LOG_DEBUG("Building list of all candidate resources Sa at frame " << currentSF.frameNo << ", subframe " << currentSF.subframeNo);

   for (uint16_t j=0; j<  N_CSR_per_SF; j++)
   {
 //    NS_LOG_DEBUG("CSR index " << j);
     std::list<SidelinkCommResourcePool::SubframeInfo> SFvector;
     for (uint32_t i = T_1_slots; i <= T_2_slots; i++)
     {
       SidelinkCommResourcePool::SubframeInfo candidateSF;
       candidateSF.subframeNo = (currentSF.subframeNo + i) % 10; // valid subframe index between 0 and 9
       candidateSF.frameNo = (currentSF.frameNo + (currentSF.subframeNo + i) / 10) % 1024;  // valid frame index between 0 and 1023
       SFvector.push_back (candidateSF);           
     }
     Sa.insert (std::pair<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > (j,SFvector)); 
   }

   return Sa;

}


std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo>> 
NrV2XUeMac::Mode2Step1 (std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Sa, SidelinkCommResourcePool::SubframeInfo currentSF,  
V2XSidelinkGrant V2XGrant, double T_2, uint16_t NSubCh,  uint16_t L_SubCh, uint32_t *iterationsCounter, double *psschThresh, uint32_t *nCSRpartial, bool OnlyReTxions)
{
   NS_LOG_FUNCTION(this);
   std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Sa_pastTx, L1;

   Sa_pastTx = Sa; 

   uint16_t N_CSR_per_SF = NSubCh - L_SubCh + 1;

   // Remove old frames used for transmission
   m_prevListUpdate.frameNo = currentSF.frameNo+1;
   m_prevListUpdate.subframeNo = currentSF.subframeNo+1;
   UpdatePastTxInfo(currentSF.frameNo+1, currentSF.subframeNo+1);

   // Print the list of CSRs (Sa)
 /*  NS_LOG_DEBUG("Printing the initial list Sa of candidate resources, after removing past transmissions");
   UnimorePrintCSR(Sa);*/

   std::list<std::pair<Time,SidelinkCommResourcePool::SubframeInfo>>::iterator pastTxIt;

   // Print the frames used for past transmissions 
 /*  NS_LOG_DEBUG("Print the frames used for past transmissions, UE " << m_rnti);
   for (pastTxIt = m_pastTxUnimore.begin (); pastTxIt != m_pastTxUnimore.end (); pastTxIt++)
   {
     NS_LOG_DEBUG("Current time: " << Simulator::Now().GetSeconds() << " Tx Time: " << pastTxIt->first.GetSeconds() << " Frame: " << pastTxIt->second.frameNo << " subframe: " << pastTxIt->second.subframeNo);
   }*/
//   if (m_rnti == m_debugNode)
//   std::cin.get();

   // Slots made unusable by the UE's own past transmissions (half duplex), projected with every
   // allowed RRI. A hash set of slot indices (frame*10 + subframe): the candidate checks below
   // are a lookup each instead of a scan of a list
   std::vector<uint16_t>::iterator RRIit;
   std::unordered_set<uint32_t> rmPastTx;
   for(RRIit = m_RRIvalues.begin(); RRIit != m_RRIvalues.end(); RRIit++)
   {
     uint16_t RRI_to_slot = *RRIit/m_slotDuration;
     for (pastTxIt = m_pastTxUnimore.begin (); pastTxIt != m_pastTxUnimore.end (); pastTxIt++)
     {
       uint16_t Q = 1;
       if ((SubtractFrames( currentSF.frameNo, pastTxIt->second.frameNo, currentSF.subframeNo, pastTxIt->second.subframeNo) <= *RRIit) && (*RRIit < (T_2 + 1)) )
       {
         Q = std::ceil( (float) T_2/ *RRIit );
       }
       for(uint16_t q = 1; q <= Q; q++)
       {
         uint32_t subframe = (pastTxIt->second.subframeNo + q*RRI_to_slot)%10; // valid subframe index between 0 and 9
         uint32_t frame = (pastTxIt->second.frameNo  + (pastTxIt->second.subframeNo + q*RRI_to_slot) / 10) % 1024;  // valid frame index between 0 and 1023
         rmPastTx.insert (frame * 10 + subframe);
       }
     }
   }

   // Now remove the frames, considering my future transmissions as well (reselection counter + RRI)
   {
     uint16_t RRI_slots = V2XGrant.m_RRI/m_slotDuration;
     for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator SaIt = Sa_pastTx.begin(); SaIt != Sa_pastTx.end(); SaIt++)
     {
       for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = SaIt->second.begin(); FrameIT != SaIt->second.end(); )
       {
         bool taken = false;
         for(uint16_t Cresel = 0; Cresel < V2XGrant.m_Cresel && !taken; Cresel++)
         {
           uint32_t subframe = (FrameIT->subframeNo + Cresel*RRI_slots) % 10;  // valid subframe index between 0 and 9
           uint32_t frame = (FrameIT->frameNo + (FrameIT->subframeNo + Cresel*RRI_slots) / 10) % 1024; // valid frame index between 0 and 1023
           taken = rmPastTx.count (frame * 10 + subframe) > 0;
         }
         FrameIT = taken ? SaIt->second.erase (FrameIT) : std::next (FrameIT);
       }
     }
   }

   uint32_t nCSRtot = 1; //ComputeResidualCSRs (L1)
   uint32_t nCSRresidual = 0;

   // Slots reserved by the other flows of this UE, with all the periods each one keeps for
   std::set<uint32_t> siblingSlots = SiblingReservedSlots (m_currentPoolDst);
   if (!siblingSlots.empty ())
   {
     uint32_t rriSlots = V2XGrant.m_RRI/m_slotDuration;
     uint32_t periods = std::max ((uint32_t) 1, (uint32_t) V2XGrant.m_Cresel);
     for (std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator SaIt = Sa_pastTx.begin(); SaIt != Sa_pastTx.end(); SaIt++)
     {
       for (std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = SaIt->second.begin(); FrameIT != SaIt->second.end(); )
       {
         uint32_t slot = FrameIT->frameNo * 10 + FrameIT->subframeNo;
         bool taken = false;
         for (uint32_t k = 0; k < periods && !taken; k++)
         {
           taken = siblingSlots.count ((slot + k * rriSlots) % 10240) > 0;
         }
         FrameIT = taken ? SaIt->second.erase (FrameIT) : std::next (FrameIT);
       }
     }
   }

   NS_LOG_DEBUG("List Sa size after removing past transmissions: " << ComputeResidualCSRs (Sa_pastTx) );
   // With a short RRI, the UE's own past transmissions can cover the whole selection window.
   // Selecting from an empty list is undefined, so ignore them for this selection.
   if (ComputeResidualCSRs (Sa_pastTx) == 0)
   {
     NS_LOG_WARN("UE " << m_rnti << ": past transmissions exclude every candidate, keeping the full window");
     Sa_pastTx = Sa;
   }
   
   // Now put Sa into L1 and start excluding reserved resources
   L1 = Sa_pastTx;
   nCSRtot = ComputeResidualCSRs (L1);
   *nCSRpartial = nCSRtot;

  /* NS_LOG_DEBUG("Printing the initial list L1 of candidate resources, after removing past transmissions");
   UnimorePrintCSR(L1);*/

 //  if (m_rnti == m_debugNode)
 //  std::cin.get();


   NS_LOG_DEBUG("Saving initial L1");
   if (m_rnti == m_debugNode)
   {
     std::ofstream L1fileAlert;
     L1fileAlert.open (m_outputPath + "L1fileAlert.txt", std::ios_base::app);
     L1fileAlert << "-----Initial L1 (after past Tx) ------ At time " << Simulator::Now().GetSeconds() << ", UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Residual resources " << nCSRtot << " ----------" << std::endl;
     for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator L1it = L1.begin(); L1it != L1.end(); L1it++)
     {
       for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = L1it->second.begin(); FrameIT != L1it->second.end(); FrameIT++)
         L1fileAlert << "CSR index " << L1it->first << " Frame " << FrameIT->frameNo << " subframe " << FrameIT->subframeNo << std::endl;
     }
     L1fileAlert.close ();
   }

   std::map < uint16_t, std::map < SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> > >::iterator sensedIt;
   double L1targetSize = GetSizeThreshold (m_txPriority);
 //  double L1targetSize = 0.2;
   while (nCSRresidual < L1targetSize * nCSRtot)
   {
     L1.clear();
     L1 = Sa_pastTx;
     NS_LOG_DEBUG("Initializing list L1. RSRP Threshold = " << *psschThresh << " dBm, L1 size " << ComputeResidualCSRs (L1)  << ", L1 Target size = " << L1targetSize);
  
     // Save the list of sensed resources
     // Remove old sensed resources (outside of the selection window)
     //   m_prevListUpdate.frameNo = frameNo+1; // Already assigned when UpdatePastTxInfo is invoked
     //   m_prevListUpdate.subframeNo = subframeNo+1;
     UpdateSensedCSR(currentSF.frameNo+1, currentSF.subframeNo+1);

     if (m_rnti == m_debugNode)
       NrV2XUeMac::UnimorePrintSensedCSR(m_sensedReservedCSRMap, currentSF, true);

  //   if (m_rnti == m_debugNode)
  //   std::cin.get();

     NS_LOG_DEBUG("UE " << m_rnti << " Now L1: remove reserved resources");
     NS_LOG_DEBUG("First: initialize the map of CSRs to be removed");
    /* std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > L1_out = Sa;
     for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator IT = L1_out.begin(); IT != L1_out.end(); IT++)
     {
       IT->second.clear();
     }*/
     // Slots reserved by others above the threshold, per subchannel, as hash sets of slot indices
     std::map<uint16_t, std::unordered_set<uint32_t> > L1_out, L1_out_full;
     for (uint16_t subCH_index = 0; subCH_index < NSubCh; subCH_index++)
     {
       L1_out[subCH_index];
       L1_out_full[subCH_index];
     }

     uint16_t Tproc0 = GetTproc0 (m_numerologyIndex);

     NS_LOG_DEBUG("Now adding the resources to be removed. The RSRP threshold is " << *psschThresh << " dBm. Only re-txions? " << OnlyReTxions);
     for (sensedIt = m_sensedReservedCSRMap.begin (); sensedIt != m_sensedReservedCSRMap.end (); sensedIt++)
     {
       std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> >::iterator sensedSFIt; 
       for (sensedSFIt = sensedIt->second.begin(); sensedSFIt != sensedIt->second.end(); sensedSFIt++)
       {
         if (SubtractFrames(currentSF.frameNo, sensedSFIt->first.frameNo, currentSF.subframeNo, sensedSFIt->first.subframeNo) > Tproc0)
         {
           for (std::vector<ReservedCSR>::iterator resIt = sensedSFIt->second.begin(); resIt != sensedSFIt->second.end(); resIt++)
           {
             uint16_t RRI_to_slot = resIt->RRI/m_slotDuration;
             if (resIt->psschRsrpDb >= *psschThresh + GetPriorityThresholdOffset (resIt->priority, m_txPriority))
             {
               if (OnlyReTxions && !(resIt->isReTx && resIt->isSameTB))
               {
                 continue;
               }
               uint16_t Q = 1;
               if ((SubtractFrames( currentSF.frameNo, sensedSFIt->first.frameNo, currentSF.subframeNo, sensedSFIt->first.subframeNo) <= (resIt->RRI /m_slotDuration)) && (resIt->RRI  < T_2) && !(resIt->isReTx))
               {
                 Q = std::ceil( (float) T_2/ resIt->RRI );
               }
               for(uint16_t q = 1; q <= Q; q++)
               {
                 uint32_t subframe = (sensedSFIt->first.subframeNo + q*RRI_to_slot)%10; // valid subframe index between 0 and 9
                 uint32_t frame = (sensedSFIt->first.frameNo  + (sensedSFIt->first.subframeNo + q*RRI_to_slot) / 10) % 1024;  // valid frame index between 0 and 1023
                 L1_out[sensedIt->first].insert (frame * 10 + subframe);
               }
             }
           }
         }
       }
     }

     // A candidate starting at subchannel c spans c..c+L-1: a reservation on subchannel m also
     // excludes the candidates c = m-L+1 .. m-1
     L1_out_full = L1_out;
     for (uint16_t subCH_index = 0; subCH_index < NSubCh; subCH_index++)
     {
       for (uint16_t j = 1; j < L_SubCh; j++)
       {
         if ((subCH_index - j) >= 0)
         {
           L1_out_full[subCH_index - j].insert (L1_out[subCH_index].begin (), L1_out[subCH_index].end ());
         }
       }
     }

     NS_LOG_DEBUG("Now removing");
     // Now remove the frames, considering my future transmissions as well (reselection counter + RRI)
     {
       uint16_t RRI_slots = V2XGrant.m_RRI/m_slotDuration;
       for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator L1it = L1.begin(); L1it != L1.end(); L1it++)
       { 
         const std::unordered_set<uint32_t> &reserved = L1_out_full[L1it->first];
         for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = L1it->second.begin(); FrameIT != L1it->second.end(); )
         {
           bool taken = false;
           for(uint16_t Cresel = 0; Cresel < V2XGrant.m_Cresel && !taken && !reserved.empty (); Cresel++)
           {
             uint32_t subframe = (FrameIT->subframeNo + Cresel*RRI_slots) % 10;  // valid subframe index between 0 and 9
             uint32_t frame = (FrameIT->frameNo + (FrameIT->subframeNo + Cresel*RRI_slots) / 10) % 1024; // valid frame index between 0 and 1023
             taken = reserved.count (frame * 10 + subframe) > 0;
           }
           FrameIT = taken ? L1it->second.erase (FrameIT) : std::next (FrameIT);
         }
       }
     }

     nCSRresidual = ComputeResidualCSRs (L1);
     *psschThresh += 3;
     *iterationsCounter += 1;

   } //end while
        
   NS_LOG_DEBUG("Saving final L1");
   if (m_rnti == m_debugNode)
   {
     std::ofstream L1fileAlert;
     L1fileAlert.open (m_outputPath + "L1fileAlert.txt", std::ios_base::app);
     L1fileAlert << "-----Final L1------ At time " << Simulator::Now().GetSeconds() << ", UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Residual resources " << nCSRresidual << " ----------" << std::endl;
     for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator L1it = L1.begin(); L1it != L1.end(); L1it++)
     {
       for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = L1it->second.begin(); FrameIT != L1it->second.end(); FrameIT++)
         L1fileAlert << "CSR index " << L1it->first << " Frame " << FrameIT->frameNo << " subframe " << FrameIT->subframeNo << std::endl;
     }
     L1fileAlert.close ();
   }

   return L1;

}


void
NrV2XUeMac::UnimorePrintCSR (std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Map)
{
  NS_LOG_FUNCTION(this);

  for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator MapIT = Map.begin(); MapIT != Map.end(); MapIT++)
  {
    NS_LOG_DEBUG("CSR index " << MapIT->first);
    for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = MapIT->second.begin(); FrameIT != MapIT->second.end(); FrameIT++)
      NS_LOG_DEBUG("Frame " << FrameIT->frameNo << " subframe " << FrameIT->subframeNo);
  }

}


void
NrV2XUeMac::UnimorePrintSensedCSR (std::map <uint16_t,std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR>> > SensedResources_Map, SidelinkCommResourcePool::SubframeInfo currentSF, bool save)
{
  NS_LOG_FUNCTION(this);
//  NS_LOG_DEBUG("Printing the list of sensed CSRs, at time: " << Simulator::Now ().GetSeconds ());
  std::map <uint16_t,std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR>> >::iterator sensedIt;

 /* NS_LOG_DEBUG("Print the list of sensed resources at SF(" << currentSF.frameNo << ", " << currentSF.subframeNo << ")");
  for (sensedIt = SensedResources_Map.begin (); sensedIt != SensedResources_Map.end (); sensedIt++)
  {
    std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> >::iterator sensedSFIt; 
    NS_LOG_DEBUG("CSR index " << sensedIt->first);
    for (sensedSFIt = sensedIt->second.begin(); sensedSFIt != sensedIt->second.end(); sensedSFIt++)
    {
      for (std::vector<ReservedCSR>::iterator resIt = sensedSFIt->second.begin(); resIt != sensedSFIt->second.end(); resIt++)
        NS_LOG_DEBUG("SF(" << sensedSFIt->first.frameNo << "," << sensedSFIt->first.subframeNo << ") RRI = " << resIt->RRI << ", RSRP = " << resIt->psschRsrpDb << ", Cresel = " << resIt->CreselRx << " from UE " << resIt->nodeId);
    }
  }*/

  std::ofstream sensingDebug;
  sensingDebug.open (m_outputPath + "UnimoreSensingDebug.txt", std::ios_base::app);
  sensingDebug << "--------------------------------------------------\r\n \r\n";
  sensingDebug << "Sensed Reservation List at RNTI " << m_rnti << " at time " << Simulator::Now ().GetSeconds () << ", SF(" << currentSF.frameNo+1 << "," << currentSF.subframeNo+1 << ")\r\n";
  for (sensedIt = SensedResources_Map.begin (); sensedIt != SensedResources_Map.end (); sensedIt++)
  {
    sensingDebug << " CSR Index " <<  (int) (*sensedIt).first << " :\r\n";
    std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR>>::iterator sensedSFIt;
    for (sensedSFIt = sensedIt->second.begin (); sensedSFIt != sensedIt->second.end (); sensedSFIt++)
    {
      for (std::vector<ReservedCSR>::iterator resIt = sensedSFIt->second.begin(); resIt != sensedSFIt->second.end(); resIt++)
      {
        sensingDebug << "      SF(" << sensedSFIt->first.frameNo+1 << "," << sensedSFIt->first.subframeNo+1 << "), reception time: " << resIt->reservationTime 
        << ", RRI = " << resIt->RRI << ", RSRP = " << resIt->psschRsrpDb << ", Cresel = " << resIt->CreselRx << " from UE " << resIt->nodeId << "\n";
      }
    }
  }
  sensingDebug.close();

}


void 
NrV2XUeMac::UpdatePastTxInfo (uint16_t current_frameNo, uint16_t current_subframeNo)
{
   NS_LOG_FUNCTION(this);
   uint16_t sensingWindow_slots = m_sensingWindow/m_slotDuration;
   current_frameNo--;
   current_subframeNo--;

   std::list<std::pair<Time,SidelinkCommResourcePool::SubframeInfo>>::iterator pastTxIterator;
   //Remove resources already used for transmission
   NS_LOG_DEBUG("Clean the frames used for past transmissions, UE " << m_rnti << " at SF(" << current_frameNo << ", " << current_subframeNo << "), Sensing window = " << sensingWindow_slots << " slots");
   // Remove old frames used for transmission
//   std::list<std::pair<Time,SidelinkCommResourcePool::SubframeInfo>>::iterator pastTxIt;
   for (pastTxIterator = m_pastTxUnimore.begin (); pastTxIterator != m_pastTxUnimore.end (); pastTxIterator++)
   {
//     NS_LOG_DEBUG("Past TX at SF(" << pastTxIterator->second.frameNo << "," << pastTxIterator->second.subframeNo << ")");
     if (SubtractFrames( current_frameNo, pastTxIterator->second.frameNo, current_subframeNo, pastTxIterator->second.subframeNo) > sensingWindow_slots)
     {
//       NS_LOG_DEBUG("Time: " << Simulator::Now().GetSeconds()-pastTxIterator->first.GetSeconds()  << " Frame: " << pastTxIterator->second.frameNo << " subframe: " << pastTxIterator->second.subframeNo << " -> Erasing (outside of S)");
       pastTxIterator = m_pastTxUnimore.erase(pastTxIterator);
       pastTxIterator--;
     }         
   }

}


void
NrV2XUeMac::UpdateSensedCSR (uint16_t current_frameNo, uint16_t current_subframeNo)
{
   NS_LOG_FUNCTION(this);
   uint16_t sensingWindow_slots = m_sensingWindow/m_slotDuration;
   current_frameNo--;
   current_subframeNo--;

   std::map < uint16_t, std::map < SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> > >::iterator sensedIt;
//   NS_LOG_INFO("Remove sensed resources outside of the selection window, UE " << m_rnti << " at SF(" << current_frameNo << ", " << current_subframeNo << "), Sensing window = " << sensingWindow_slots << " slots");
   for (sensedIt = m_sensedReservedCSRMap.begin (); sensedIt != m_sensedReservedCSRMap.end (); sensedIt++)
   {
     std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR>>::iterator sensedSFIt; 
     for (sensedSFIt = sensedIt->second.begin(); sensedSFIt != sensedIt->second.end(); /*no increment*/)
     {
       if (SubtractFrames( current_frameNo, sensedSFIt->first.frameNo, current_subframeNo, sensedSFIt->first.subframeNo) > sensingWindow_slots)
       {
//         NS_LOG_DEBUG("CSR index " << sensedIt->first << " SF(" << sensedSFIt->first.frameNo << "," << sensedSFIt->first.subframeNo << ") -> Erasing (outside of S)" );
         sensedSFIt = sensedIt->second.erase(sensedSFIt);  
       }
       else
       {
         sensedSFIt++;
       }
     }
   } // end for (sensedIt = m_sensedReservedCSRMap.begin (); sensedIt != m_sensedReservedCSRMap.end (); sensedIt++)

}



SidelinkCommResourcePool::SubframeInfo
NrV2XUeMac::UnimoreUpdateReservation (uint32_t frameNo, uint32_t subframeNo, uint16_t RRI_slots)
{
  NS_LOG_FUNCTION(this);

  SidelinkCommResourcePool::SubframeInfo updatedSF;

  uint32_t SFtemp = subframeNo;
  SFtemp--;
  subframeNo = (SFtemp + RRI_slots) % 10 + 1;
  frameNo--;
  frameNo = (frameNo + (SFtemp + RRI_slots) / 10) % 1024 +1;
  
  updatedSF.frameNo = frameNo;
  updatedSF.subframeNo = subframeNo;

  return updatedSF;
}



void
NrV2XUeMac::DoSubframeIndication (uint32_t frameNo, uint32_t subframeNo)
{
   NS_LOG_FUNCTION (this << " Frame no. " << frameNo << " subframe no. " << subframeNo << " UE " << m_rnti);
   m_frameNo = frameNo;
   m_subframeNo = subframeNo;

   // TODO FIXME New for V2V

   bool aperiodicTraffic = false;
   uint32_t nodeId = 0;
//   uint32_t RNGframe, RNGsubframe;
   uint16_t TB_RBs = 0;

   RefreshHarqProcessesPacketBuffer ();
   if ((Simulator::Now () >= m_bsrLast + m_bsrPeriodicity) && (m_freshUlBsr == true))
   {
	SendReportBufferNistStatus ();
	m_bsrLast = Simulator::Now ();
	m_freshUlBsr = false;
	m_harqProcessId = (m_harqProcessId + 1) % HARQ_PERIOD; // HARQ_PERIOD = 7
   }

   //Sidelink Processes
   //There is a delay between the MAC scheduling and the transmission so we assume that we are ahead
   subframeNo += UL_PUSCH_TTIS_DELAY;
   if (subframeNo > 10)
   {
     ++frameNo;
     if (frameNo > 1024)
     {
       frameNo = 1;
       if (Simulator::Now ().GetSeconds () * 1000 > m_millisecondsFromLastAbsSFNUpdate + 1000.0)  //Useless
       //check whether the SFN cycle has not just been updated
       {
	 m_absSFN ++;
         m_millisecondsFromLastAbsSFNUpdate = Simulator::Now ().GetSeconds () * 1000;
       }
     }     
     subframeNo -= 10;
   }

//   NS_LOG_INFO (this << " Adjusted Frame no. " << frameNo << " subframe no. " << subframeNo);
   SidelinkCommResourcePool::SubframeInfo currentSF, estSF;
   estSF = SimulatorTimeToSubframe(Simulator::Now (), m_slotDuration);
   currentSF.frameNo = frameNo;
   currentSF.subframeNo = subframeNo;

   NS_LOG_INFO (this << " Adjusted Frame no. " << frameNo << " subframe no. " << subframeNo << ". Estimated: SF(" << estSF.frameNo << "," << estSF.subframeNo << ")");

 //  NS_LOG_DEBUG("Previous list update at SF(" << m_prevListUpdate.frameNo << "," << m_prevListUpdate.subframeNo << ")");

   if (SubtractFrames(frameNo, m_prevListUpdate.frameNo, subframeNo, m_prevListUpdate.subframeNo) >= 1000 )
   {
   //  NS_LOG_DEBUG("----------------------------");
     m_prevListUpdate.frameNo = frameNo;
     m_prevListUpdate.subframeNo = subframeNo;
     UpdatePastTxInfo(frameNo, subframeNo);
     UpdateSensedCSR(frameNo, subframeNo);
    // std::cin.get();
   }


   // V2X Stuff
   //Communication (D2D)
   if ((Simulator::Now () >= m_slBsrLast + m_slBsrPeriodicity) && (m_freshSlBsr == true))
   {
     SendSidelinkReportBufferStatus ();
     m_slBsrLast = Simulator::Now ();
     m_freshSlBsr = false; 
     //m_harqProcessId = (m_harqProcessId + 1) % HARQ_PERIOD; //is this true?
   }

   std::map <uint32_t, PoolInfo>::iterator poolIt;

   // One pool entry per destination group, so one sidelink process per flow. The flows are served
   // in priority order: when two of them hold the same slot, the most important one transmits
   std::vector<std::map <uint32_t, PoolInfo>::iterator> poolOrder;
   for (poolIt = m_sidelinkTxPoolsMap.begin() ; poolIt != m_sidelinkTxPoolsMap.end() ; poolIt++)
   {
     poolOrder.push_back (poolIt);
   }
   if (poolOrder.size () > 1)
   {
     std::stable_sort (poolOrder.begin (), poolOrder.end (),
                       [this] (const std::map <uint32_t, PoolInfo>::iterator &a, const std::map <uint32_t, PoolInfo>::iterator &b)
                       { return PendingPriority (a->first) < PendingPriority (b->first); });
   }

   for (std::size_t poolIndex = 0; poolIndex < poolOrder.size (); ++poolIndex)
   {
     poolIt = poolOrder[poolIndex];
     m_currentPoolDst = poolIt->first;
     aperiodicTraffic = false;
     TB_RBs = 0;
     if ((poolIt -> second.m_pool -> IsV2XEnabled() || true) && m_slGrantMcs != 0)  // If the pool is V2X enabled
     { 
       //TODO V2X stuff
       Ptr<PacketBurst> emptyPburst = CreateObject <PacketBurst> ();
       poolIt->second.m_miSlHarqProcessPacket = emptyPburst;
       //Get the BSR for this pool
       //If we have data in the queue
       //find the BSR for that pool (will also give the SidelinkLcIdentifier)
       std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::iterator itBsr;
       for (itBsr = m_slBsrReceived.begin () ;  itBsr != m_slBsrReceived.end () ; itBsr++)
       {

	 if (itBsr->first.dstL2Id == poolIt->first)
	 {
	   //This is the BSR for the pool 
	   if (itBsr->second.V2XTrafficType == 0X00)
           {
	     NS_LOG_DEBUG (this << " Periodic traffic");
           }
	   else if (itBsr->second.V2XTrafficType == 0X01)
	   {
	     NS_LOG_DEBUG (this << " Aperiodic traffic");
	     aperiodicTraffic = true;
	   }
	   nodeId = itBsr->second.V2XNodeId;
	   m_txPriority = itBsr->second.V2XPPPP;
	   m_txPerTb = itBsr->second.V2XTxPerTb;
         //  NS_LOG_DEBUG("Node ID = " << nodeId);

	   break;
	 }//end if (itBsr->first.dstL2Id == poolIt->first)
       }// end for (itBsr = m_slBsrReceived.begin () ;  itBsr != m_slBsrReceived.end () ; itBsr++)
    
       if (itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0)  // If there is no data to transmit
       {
	 NS_LOG_DEBUG (this << " no BSR received. Assume no data to transfer. Valid grant? " << poolIt->second.m_V2X_grant_received);
         if (poolIt->second.m_V2X_grant_received) // If the UE has a valid reservation
         {
           if (poolIt->second.m_currentV2XGrant.m_Cresel > 0 && poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_nextReservedFrame == frameNo
               && poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_nextReservedSubframe == subframeNo)
           {
             // Update grant reselection parameters anyway, even if higher layers did not request Tx
             poolIt->second.m_currentV2XGrant.m_Cresel--;
             NS_LOG_INFO("Cresel decremented to: " << poolIt->second.m_currentV2XGrant.m_Cresel);
             if (poolIt->second.m_currentV2XGrant.m_Cresel == 0 ) //TODO FIXME 
             { 
               poolIt->second.m_V2X_grant_received = false; //GRANT HAS EXPIRED, next time will be recomputed
             }

             for (std::map<uint16_t, V2XSchedulingInfo>::iterator grantsIT = poolIt->second.m_currentV2XGrant.m_grantTransmissions.begin(); grantsIT != poolIt->second.m_currentV2XGrant.m_grantTransmissions.end(); grantsIT++)
             {
               SidelinkCommResourcePool::SubframeInfo updatedSF = UnimoreUpdateReservation (grantsIT->second.m_nextReservedFrame, grantsIT->second.m_nextReservedSubframe, poolIt->second.m_currentV2XGrant.m_RRI/m_slotDuration);

               grantsIT->second.m_nextReservedFrame = updatedSF.frameNo;
               grantsIT->second.m_nextReservedSubframe = updatedSF.subframeNo;

               updatedSF = UnimoreUpdateReservation (grantsIT->second.m_ReEvaluationFrame, grantsIT->second.m_ReEvaluationSubframe, poolIt->second.m_currentV2XGrant.m_RRI/m_slotDuration);
 
               grantsIT->second.m_ReEvaluationFrame = updatedSF.frameNo;
               grantsIT->second.m_ReEvaluationSubframe = updatedSF.subframeNo;

               NS_LOG_UNCOND("Now: SF(" << frameNo << "," << subframeNo << "). Grant index " << grantsIT->first << ": just updated reservation without data to Tx: SF(" << grantsIT->second.m_nextReservedFrame << "," << grantsIT->second.m_nextReservedSubframe << ")");
               NS_LOG_INFO("Now: SF(" << frameNo << "," << subframeNo << "). Grant index " << grantsIT->first << ": just updated re-evaluation without data to Tx: SF(" << grantsIT->second.m_ReEvaluationFrame << "," << grantsIT->second.m_ReEvaluationSubframe << ")"); 

               if (grantsIT->first == 1)
               {
                 NS_LOG_INFO("This is initial transmission, enable re-evaluation check");
                 grantsIT->second.m_EnableReEvaluation = true; // Re-evaluate next selected resource
               }
               else
               { 
                 SidelinkCommResourcePool::SubframeInfo previousSF, currSF;
                 previousSF.frameNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[grantsIT->first-1].m_nextReservedFrame;
                 previousSF.subframeNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[grantsIT->first-1].m_nextReservedSubframe;

                 currSF.frameNo = grantsIT->second.m_nextReservedFrame;
                 currSF.subframeNo = grantsIT->second.m_nextReservedSubframe;

                 uint32_t slotsDiff = EvaluateSlotsDifference(previousSF, currSF, m_maxPDB/m_slotDuration);
                 if (slotsDiff < 32)
                   grantsIT->second.m_EnableReEvaluation = false; // Re-evaluate next selected resource
                 else
                   grantsIT->second.m_EnableReEvaluation = true; // Re-evaluate next selected resource
                 NS_LOG_INFO("This is not the initial transmission. Previous SF(" << previousSF.frameNo << "," << previousSF.subframeNo << "), current SF(" << currSF.frameNo << "," 
                 << currSF.subframeNo << "), slots difference = " << slotsDiff << ". Enabled ? " << grantsIT->second.m_EnableReEvaluation);
               }
             }
//             NrV2XUeMac::ReservationsStats[m_rnti].UnutilizedReservations += 1;
             NrV2XUeMac::ReservationsStats[m_rnti].UnutilizedReservations += poolIt->second.m_currentV2XGrant.m_grantTransmissions.size();
//             std::cin.get();
           } //end if (poolIt->second.m_currentV2XGrant.m_Cresel > 0 && poolIt->second.m_currentV2XGrant.m_nextReservedFrame == frameNo && poolIt->second.m_currentV2XGrant.m_nextReservedSubframe == subframeNo)
         } //end if (poolIt->second.m_V2X_grant_received) 
       } //end if (itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0) 

       if (m_rcs)
       {
         RcsSchedule (poolIt, itBsr, frameNo, subframeNo);
       }
       else if (poolIt->second.m_pool->GetSchedulingType() == SidelinkCommResourcePool::UE_SELECTED)
       {
	 if (!(itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0) && !(*itBsr).second.alreadyUESelected)
         {
           // Head-of-queue sizing (TS 38.321 §5.22.1.4): a grant serves the head
           // SDU, not the whole RLC queue. For single-SDU queues the min() below
           // collapses to txQueueSize + RLC_UM_HEADER_BYTES (the V2X tag's packet
           // size overestimates the head by its fixed header allowance), keeping
           // the legacy arithmetic bit-identical.
           uint32_t oversizeBytes = (*itBsr).second.txQueueSize + RLC_UM_HEADER_BYTES;
           if ((*itBsr).second.V2XPacketSize > 0)
             {
               oversizeBytes = std::min ((uint32_t) ((*itBsr).second.V2XPacketSize + RLC_UM_HEADER_BYTES), oversizeBytes);
             }
           // A head SDU larger than the whole channel can carry never fits a
           // reservation: every slot would trigger a size reselection and the
           // SDU would stay queued for ever. Drop it.
           if (m_NRamc->GetSlMaxTbSize (m_slGrantMcs, m_nsubCHsize, m_BW_RBs) < oversizeBytes)
           {
             DiscardQueuedPacket (itBsr, "oversize");
           }
         }
	 if (!(itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0) && !(*itBsr).second.alreadyUESelected) //that is, if UE needs to transmit new data
         {
           NS_LOG_INFO (this << " SL BSR size=" << m_slBsrReceived.size ());
           // A grant cycle whose first TB already went out (TxIndex > 1) must run
           // to its last blind-retransmission slot: the announced slots are
           // reserved and the remaining slots carry the same TB (TS 38.321
           // 5.22.1.4.2). Replacing the grant mid-cycle abandons those slots.
           bool grantCycleInFlight = poolIt->second.m_V2X_grant_received
               && poolIt->second.m_currentV2XGrant.m_TxIndex > 1;
           if (!grantCycleInFlight
               && (!poolIt->second.m_V2X_grant_received || ((*itBsr).second.V2XMessageType == 0x01 && (*itBsr).second.isNewV2X)))
           {
             (*itBsr).second.isNewV2X = false;
             V2XSidelinkGrant processedV2Xgrant;
             NS_LOG_DEBUG("TxQueue: " << (*itBsr).second.txQueueSize);
             SidelinkCommResourcePool::SubframeInfo SFpkt;
             SFpkt = SimulatorTimeToSubframe(Seconds(itBsr->second.V2XGenTime), m_slotDuration);
             NS_LOG_DEBUG("Packet generated at: " << itBsr->second.V2XGenTime << " = SF(" << SFpkt.frameNo << "," << SFpkt.subframeNo << "), with PDB = " << itBsr->second.V2XPdb << " ms. No valid grant, creating a new one");

//             if (m_rnti == m_debugNode)
//             std::cin.get();

             processedV2Xgrant = V2XSelectResources (frameNo, subframeNo, itBsr->second.V2XPdb, itBsr->second.V2XPrsvp, itBsr->second.V2XMessageType, itBsr->second.V2XTrafficType, itBsr->second.V2XReselectionCounter, itBsr->second.V2XPacketSize, itBsr->second.V2XReservationSize, COUNTER); 

//             NrV2XUeMac::ReservationsStats[m_rnti].CounterReselections += 1;
             NrV2XUeMac::ReservationsStats[m_rnti].CounterReselections += processedV2Xgrant.m_grantTransmissions.size();

             if ((*itBsr).second.V2XMessageType == 0x01)
             {
               processedV2Xgrant.m_Cresel = 0; 
             }
             // Now assign the subframe!
             poolIt->second.m_currentV2XGrant = processedV2Xgrant;
             poolIt->second.m_V2X_grant_received = true;
             poolIt->second.m_V2X_grant_fresh = true;            
                 
         //    poolIt->second.m_currentV2XGrant.m_tbSize = m_amc->GetUlTbSizeFromMcs ((int) poolIt->second.m_currentV2XGrant.m_mcs, (int) poolIt->second.m_currentV2XGrant.m_rbLenPssch) / 8;
             NS_LOG_UNCOND("UE MAC: just made UE selection. Now: F:" << frameNo << ", SF:" << subframeNo);
           } //end if (!poolIt->second.m_V2X_grant_received || ((*itBsr).second.V2XMessageType == 0x01 && (*itBsr).second.isNewV2X))
         } //END OF if (!(*itBsr).second.alreadyUESelected && !(itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0))
       } //END OF if (poolIt->second.m_pool->GetSchedulingType() == SidelinkCommResourcePool::UE_SELECTED)

//       if (poolIt->second.m_V2X_grant_received && !(*itBsr).second.alreadyUESelected && !(itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0) && aperiodicTraffic) // without frame boundary, now not needed
       if (poolIt->second.m_V2X_grant_received && !(*itBsr).second.alreadyUESelected && !(itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0)) // without frame boundary, now not needed
       {
         NS_LOG_INFO("Grant selection " << poolIt->second.m_currentV2XGrant.m_TxIndex << " out of " << poolIt->second.m_currentV2XGrant.m_grantTransmissions.size());
         SidelinkCommResourcePool::SubframeInfo SFpkt;
         SFpkt = SimulatorTimeToSubframe(Seconds(itBsr->second.V2XGenTime), m_slotDuration);

         NS_LOG_DEBUG("Packet generated at: " << itBsr->second.V2XGenTime << " = SF(" << SFpkt.frameNo << "," << SFpkt.subframeNo << "), next reservation at SF(" << poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_nextReservedFrame << "," << poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_nextReservedSubframe << ")");

         NS_LOG_INFO("Queue " <<  (*itBsr).second.txQueueSize);
         double ReservationDelay = SubtractFrames(poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_nextReservedFrame, SFpkt.frameNo, poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_nextReservedSubframe, SFpkt.subframeNo)*m_slotDuration; //Expressed in ms
         NS_LOG_DEBUG("Reservation delay (current tx) = " << ReservationDelay << " ms, PDB = " << itBsr->second.V2XPdb << " ms");

         double ReTxReservationDelay;
         ReTxReservationDelay = 0;
         if (poolIt->second.m_currentV2XGrant.m_TxIndex == 1 && poolIt->second.m_currentV2XGrant.m_TxNumber > 1)
         {
           // the latest retransmission decides, with one retransmission this is index 2 as before
           for (uint16_t k = 2; k <= poolIt->second.m_currentV2XGrant.m_TxNumber; k++)
           {
             ReTxReservationDelay = std::max (ReTxReservationDelay, (double) SubtractFrames(poolIt->second.m_currentV2XGrant.m_grantTransmissions[k].m_nextReservedFrame, SFpkt.frameNo, poolIt->second.m_currentV2XGrant.m_grantTransmissions[k].m_nextReservedSubframe, SFpkt.subframeNo)*m_slotDuration); //Expressed in ms
           }
         }
         NS_LOG_DEBUG("Reservation delay (next tx) = " << ReTxReservationDelay << " ms, PDB = " << itBsr->second.V2XPdb << " ms");

         uint16_t TBlen_subCH, TBLen_RBs;
         // Head-of-queue sizing (TS 38.321 5.22.1.4): the TB must carry the head
         // SDU, not the aggregate RLC queue. min() keeps the legacy single-SDU
         // request (txQueueSize + RLC_UM_HEADER_BYTES) bit-identical.
         uint32_t grantBytes = (*itBsr).second.txQueueSize + RLC_UM_HEADER_BYTES;
         if ((*itBsr).second.V2XPacketSize > 0)
           {
             grantBytes = std::min ((uint32_t) ((*itBsr).second.V2XPacketSize + RLC_UM_HEADER_BYTES), grantBytes);
           }
    	 poolIt->second.m_currentV2XGrant.m_tbSize = m_NRamc->GetSlSubchAndTbSizeFromMcs (grantBytes, poolIt->second.m_currentV2XGrant.m_mcs, m_nsubCHsize, m_BW_RBs, &TBlen_subCH, &TBLen_RBs) / 8;
         TB_RBs  = TBLen_RBs;
         NS_LOG_DEBUG("Allocated " << poolIt->second.m_currentV2XGrant.m_tbSize << " B, with " <<  (*itBsr).second.txQueueSize << " B in the queue. PSSCH length = " << TBLen_RBs << " RBs, reservation is " << poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_rbLenPssch << " RBs");

//         double NewPDB = std::floor( itBsr->second.V2XGenTime*1000 + itBsr->second.V2XPdb -Simulator::Now().GetMilliSeconds() );
//        NS_LOG_DEBUG("PDB = " << itBsr->second.V2XPdb);
//        std::cin.get();

         if (!m_rcs && ( (ReservationDelay > itBsr->second.V2XPdb) || (ReTxReservationDelay > itBsr->second.V2XPdb) ) && poolIt->second.m_currentV2XGrant.m_TxIndex == 1)
         {
           // With adaptive reservation the first packet after an RRI change can miss the old slot
           NS_ASSERT_MSG(aperiodicTraffic || m_adaptiveReservation, "Periodic traffic should not generate latency reselections");
//           NrV2XUeMac::ReservationsStats[m_rnti].LatencyReselections += 1;
//           if (poolIt->second.m_currentV2XGrant.m_rbLenPssch < TBLen_RBs)
           if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_rbLenPssch < TBLen_RBs)
           {
//             NrV2XUeMac::ReservationsStats[m_rnti].SizeReselections += 1;
             NS_LOG_DEBUG("Now: Latency and Size Reselection");
           }
           else
             NS_LOG_DEBUG("Now: Latency Reselection");
//           std::cin.get();
           V2XSidelinkGrant newV2Xgrant;

           if (m_oneShot)
           {
             NS_FATAL_ERROR("One shot strategy is deprecated and not working");
          /*   if (poolIt->second.m_currentV2XGrant.m_rbLenPssch < TBLen_RBs)
               newV2Xgrant = V2XSelectResources (frameNo, subframeNo, itBsr->second.V2XPdb, itBsr->second.V2XPrsvp, itBsr->second.V2XMessageType, itBsr->second.V2XTrafficType, 1, itBsr->second.V2XPacketSize, itBsr->second.V2XReservationSize, LATENCYandSIZE); 
             else
               newV2Xgrant = V2XSelectResources (frameNo, subframeNo, itBsr->second.V2XPdb, itBsr->second.V2XPrsvp, itBsr->second.V2XMessageType, itBsr->second.V2XTrafficType, 1, itBsr->second.V2XPacketSize, itBsr->second.V2XReservationSize, LATENCY); 
             m_tmpV2XGrant = poolIt->second.m_currentV2XGrant;
             m_oneShotGrant = true;*/
           }
           else 
           {
             if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_rbLenPssch < TBLen_RBs)
             {
               newV2Xgrant = V2XSelectResources (frameNo, subframeNo, itBsr->second.V2XPdb, itBsr->second.V2XPrsvp, itBsr->second.V2XMessageType, itBsr->second.V2XTrafficType, itBsr->second.V2XReselectionCounter, itBsr->second.V2XPacketSize, itBsr->second.V2XReservationSize, LATENCYandSIZE); 
               NrV2XUeMac::ReservationsStats[m_rnti].SizeReselections += newV2Xgrant.m_grantTransmissions.size();
             }
             else
               newV2Xgrant = V2XSelectResources (frameNo, subframeNo, itBsr->second.V2XPdb, itBsr->second.V2XPrsvp, itBsr->second.V2XMessageType, itBsr->second.V2XTrafficType, itBsr->second.V2XReselectionCounter, itBsr->second.V2XPacketSize, itBsr->second.V2XReservationSize, LATENCY); 
             NrV2XUeMac::ReservationsStats[m_rnti].LatencyReselections += newV2Xgrant.m_grantTransmissions.size();
           }
           poolIt->second.m_V2X_grant_fresh = true;
           poolIt->second.m_currentV2XGrant = newV2Xgrant;
         }
         else if (!m_rcs && poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_rbLenPssch < TBLen_RBs && poolIt->second.m_currentV2XGrant.m_TxIndex == 1)
         {
         //  NS_ASSERT_MSG(aperiodicTraffic, "Periodic traffic should not generate size reselections");
           NS_LOG_DEBUG("Now: Size Reselection");
         //  std::cin.get();
//           NrV2XUeMac::ReservationsStats[m_rnti].SizeReselections += 1;
           V2XSidelinkGrant newV2Xgrant;
       //    SidelinkCommResourcePool::SubframeInfo nextReservedSF; 
       //    nextReservedSF.frameNo = poolIt->second.m_currentV2XGrant.m_nextReservedFrame;
       //    nextReservedSF.subframeNo = poolIt->second.m_currentV2XGrant.m_nextReservedSubframe;

           if (m_oneShot)
           {
           /*  newV2Xgrant = V2XSelectResources (frameNo, subframeNo, itBsr->second.V2XPdb, itBsr->second.V2XPrsvp, itBsr->second.V2XMessageType, itBsr->second.V2XTrafficType, 1, itBsr->second.V2XPacketSize, itBsr->second.V2XReservationSize, SIZE); 
           
             NS_LOG_DEBUG("New reservation at SF(" << newV2Xgrant.m_nextReservedFrame << "," << newV2Xgrant.m_nextReservedSubframe 
             << "). Old reservation at SF(" << nextReservedSF.frameNo << "," << nextReservedSF.subframeNo << ")");
             NS_LOG_DEBUG("New diff = " << SubtractFrames(newV2Xgrant.m_nextReservedFrame, frameNo, newV2Xgrant.m_nextReservedSubframe, subframeNo) << ", old diff = " << SubtractFrames(nextReservedSF.frameNo, frameNo, nextReservedSF.subframeNo, subframeNo));

             if ( SubtractFrames(newV2Xgrant.m_nextReservedFrame, frameNo, newV2Xgrant.m_nextReservedSubframe, subframeNo) >= SubtractFrames(nextReservedSF.frameNo, frameNo, nextReservedSF.subframeNo, subframeNo) )
             {
               NS_LOG_INFO("Manually update the current grant");
               NONONONONOUnimoreUpdateReservation (poolIt); //Now deprecated, does not work any more

               nextReservedSF.frameNo = poolIt->second.m_currentV2XGrant.m_nextReservedFrame;
               nextReservedSF.subframeNo = poolIt->second.m_currentV2XGrant.m_nextReservedSubframe;

               NS_LOG_DEBUG("New reservation at SF(" << newV2Xgrant.m_nextReservedFrame << "," << newV2Xgrant.m_nextReservedSubframe << "). Old reservation at SF(" << nextReservedSF.frameNo << "," << nextReservedSF.subframeNo << ")");
               NS_LOG_DEBUG("New diff = " << SubtractFrames(newV2Xgrant.m_nextReservedFrame, frameNo, newV2Xgrant.m_nextReservedSubframe, subframeNo) << ", old diff = " << SubtractFrames(nextReservedSF.frameNo, frameNo, nextReservedSF.subframeNo, subframeNo));
          //     std::cin.get(); 
             }

             m_tmpV2XGrant = poolIt->second.m_currentV2XGrant;
             m_oneShotGrant = true;*/
           }
           else 
           {
             newV2Xgrant = V2XSelectResources (frameNo, subframeNo, itBsr->second.V2XPdb, itBsr->second.V2XPrsvp, itBsr->second.V2XMessageType, itBsr->second.V2XTrafficType, itBsr->second.V2XReselectionCounter, itBsr->second.V2XPacketSize, itBsr->second.V2XReservationSize, SIZE); 
             NrV2XUeMac::ReservationsStats[m_rnti].SizeReselections += newV2Xgrant.m_grantTransmissions.size(); 
           }

           poolIt->second.m_V2X_grant_fresh = true;
           poolIt->second.m_currentV2XGrant = newV2Xgrant;

         }
         else
         {
           NS_LOG_DEBUG("Packet respects the current reservation");
         }


         //std::cin.get();

         NS_LOG_DEBUG("Re-eval next selected resource? " << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation 
         << ". Re-eval at SF(" << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationFrame << "," << 
         poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationSubframe << "). Selected at SF(" << 
         poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame << "," << 
         poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe << ")");

      //   std::cin.get();
//         if (m_reEvaluation && SubtractFrames(poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame, frameNo, 
//             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe, subframeNo) >= GetTproc1 (m_numerologyIndex))
         if (!m_rcs && SubtractFrames(poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame, frameNo, 
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe, subframeNo) >= GetTproc1 (m_numerologyIndex))
         {
           if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationFrame == frameNo && poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationSubframe == subframeNo)
           {
             NS_LOG_DEBUG("Re-evaluation now SF(" << frameNo << "," << subframeNo << ")");
//            if (m_reEvaluation && poolIt->second.m_V2X_grant_fresh)
             if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation)
             {
//               std::cin.get();
//               ReEvaluateResources(poolIt->second.m_currentV2XGrant, itBsr->second);
               ReEvaluateResources(currentSF, poolIt, itBsr->second);
             }
             else if (m_preemption)
             {
               // Announced in an earlier SCI: only a higher priority reservation can take it
               CheckPreemption (currentSF, poolIt, itBsr->second);
             }

           }
           else if (SubtractFrames(poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationFrame, frameNo, 
                    poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationSubframe, subframeNo) >= 0 && m_allSlotsReEvaluation)
           {
             NS_LOG_DEBUG("Re-evaluation now SF(" << frameNo << "," << subframeNo << ")");
//            if (m_reEvaluation && poolIt->second.m_V2X_grant_fresh)
             if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation)
             {
//               std::cin.get();
//               ReEvaluateResources(poolIt->second.m_currentV2XGrant, itBsr->second);
               ReEvaluateResources(currentSF, poolIt, itBsr->second);
             }
           }
         }
         else
         {
           if(SubtractFrames(poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame, frameNo,
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe, subframeNo) < GetTproc1 (m_numerologyIndex))
           {
             NS_LOG_DEBUG("Packet arrived too late for re-evaluation");
           }
           else
           {
             NS_LOG_DEBUG("Re-evaluation not enabled");
           }
         }

         if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame == frameNo &&
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe == subframeNo)
         {
           NS_LOG_INFO("Received grant for SF(" << frameNo << ", " << subframeNo << ")");

           m_updateReservation = true;
           m_validReservation = true; 
           NrV2XUeMac::ReservationsStats[m_rnti].Reservations += 1;
//           NrV2XUeMac::ReservationsStats[m_rnti].Reservations += poolIt->second.m_currentV2XGrant.m_grantTransmissions.size();

           if (m_oneShotGrant)
             m_updateReservation = false;

	   // Change also the fresh grant
       /*    if (poolIt->second.m_V2X_grant_fresh)
           { 
	    // poolIt->second.m_currentV2XGrant = poolIt->second.m_currentV2XGrant;
	     m_aperiodicV2XGrant =  poolIt->second.m_currentV2XGrant;
	     // Need to make sure that no other transmission occurs before the first
           }
	   else
	   {
	     m_aperiodicV2XGrant = poolIt->second.m_currentV2XGrant;			
	   }*/

	   NS_LOG_DEBUG("Current SF(" << frameNo << "," << subframeNo << ")");
	   NS_LOG_DEBUG("Send the packet at SF(" << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame << "," 
           << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe << ")");

	   (*itBsr).second.alreadyUESelected = true; //FIXME please change the name of this member
           //Compute the TB size
           uint16_t TBlen_subCH, TBLen_RBs;
           // Head-of-queue sizing (TS 38.321 5.22.1.4): serve the head SDU, not
           // the aggregate queue; bit-identical for single-SDU queues (min()).
           uint32_t grantBytes = (*itBsr).second.txQueueSize + RLC_UM_HEADER_BYTES;
           if ((*itBsr).second.V2XPacketSize > 0)
             {
               grantBytes = std::min ((uint32_t) ((*itBsr).second.V2XPacketSize + RLC_UM_HEADER_BYTES), grantBytes);
             }
    	   poolIt->second.m_currentV2XGrant.m_tbSize = m_NRamc->GetSlSubchAndTbSizeFromMcs (grantBytes, poolIt->second.m_currentV2XGrant.m_mcs, m_nsubCHsize, m_BW_RBs, &TBlen_subCH, &TBLen_RBs) / 8;
 	//   poolIt->second.m_currentV2XGrant.m_tbSize = m_amc->GetUlTbSizeFromMcs ((int) poolIt->second.m_currentV2XGrant.m_mcs, (int) poolIt->second.m_currentV2XGrant.m_rbLenPssch) / 8;
           NS_LOG_DEBUG("Allocated " << poolIt->second.m_currentV2XGrant.m_tbSize << " B, with " <<  (*itBsr).second.txQueueSize << " B in the queue. PSSCH length = " << TBLen_RBs << " RBs, reservation is " << poolIt->second.m_currentV2XGrant.m_grantTransmissions[1].m_rbLenPssch << " RBs");
            
           TxPacketInfo tmpInfo;
           tmpInfo.packetID = itBsr->second.V2XPacketID;
           tmpInfo.txTime = Simulator::Now().GetSeconds();
           tmpInfo.selTrigger = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_SelectionTrigger;

	   if (poolIt->second.m_V2X_grant_fresh)	
   	   {	
	     NS_LOG_INFO("Fresh Grant");
             poolIt->second.m_v2xTx = poolIt->second.m_pool->GetV2XSlTransmissions (frameNo, subframeNo, poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbStartPscch, 
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbStartPssch, poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch, 
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPscch, poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame, 
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe, 0);

             if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation) 
             {
               // add check if its second transmission, second transmission is announced
               NS_LOG_DEBUG("Packet " << itBsr->second.V2XPacketID << " transmitted without being announced");
               tmpInfo.announced = false;
               poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation = false;
//               PKTsType << itBsr->second.V2XPacketID << ",0," << poolIt->second.m_currentV2XGrant.m_SelectionTrigger << "," << Simulator::Now().GetSeconds() << std::endl;
             }
             else
             {
               NS_LOG_DEBUG("Packet " << itBsr->second.V2XPacketID << " transmitted after being announced");
               tmpInfo.announced = true;
               poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation = true;
//               PKTsType << itBsr->second.V2XPacketID << ",1," << poolIt->second.m_currentV2XGrant.m_SelectionTrigger << "," << Simulator::Now().GetSeconds() << std::endl;
               NS_ASSERT_MSG(poolIt->second.m_currentV2XGrant.m_TxIndex != 1, "Newly selected packets should always be re-evaluated");
             }
//             std::cin.get();
             if (poolIt->second.m_currentV2XGrant.m_TxIndex == poolIt->second.m_currentV2XGrant.m_TxNumber)
               poolIt->second.m_V2X_grant_fresh = false; //we have just used this grant for the first time 
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation = false; 
	   }
           else // If the packet respects the reservation
	   {
             NS_LOG_INFO("Reused Grant, now: SF(" << frameNo << "," << subframeNo << ")");
             poolIt->second.m_v2xTx = poolIt->second.m_pool->GetV2XSlTransmissions (frameNo, subframeNo, poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbStartPscch,
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbStartPssch, poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch, 
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPscch, poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame, 
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe, 0);
             if (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation)
             {
               NS_LOG_DEBUG("Packet " << itBsr->second.V2XPacketID << " transmitted without being announced");
               tmpInfo.announced = false;
               poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_announced = false;
//               PKTsType << itBsr->second.V2XPacketID << ",0," << poolIt->second.m_currentV2XGrant.m_SelectionTrigger << "," << Simulator::Now().GetSeconds() << std::endl;
             }
             else
             {
               NS_LOG_DEBUG("Packet " << itBsr->second.V2XPacketID << " transmitted after being announced");
               tmpInfo.announced = true;
               poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_announced = true;
//               PKTsType << itBsr->second.V2XPacketID << ",1," << poolIt->second.m_currentV2XGrant.m_SelectionTrigger << "," << Simulator::Now().GetSeconds() << std::endl;
             }
 //            std::cin.get();
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation = false; 
	   }

       /*    NrV2XUeMac::TxPacketsStats.push_back(tmpInfo);

           if (Simulator::Now ().GetSeconds() - NrV2XUeMac::prevPrintTime_packetInfo > m_savingPeriod)
           {
             NrV2XUeMac::prevPrintTime_packetInfo = Simulator::Now ().GetSeconds();
             std::ofstream PKTsType;
             PKTsType.open (m_outputPath + "PacketsType.txt", std::ios_base::app);
             for(std::vector<TxPacketInfo>::iterator iiT = NrV2XUeMac::TxPacketsStats.begin(); iiT != NrV2XUeMac::TxPacketsStats.end(); iiT++)
             {
               PKTsType << iiT->packetID << "," << (int) iiT->announced << "," << iiT->selTrigger << "," << iiT->txTime << std::endl;
             }
             PKTsType.close();
             NrV2XUeMac::TxPacketsStats.clear();
           }*/

           if (m_updateReservation)
           {
    	     if (poolIt->second.m_currentV2XGrant.m_Cresel > 0)
             {
               if (poolIt->second.m_currentV2XGrant.m_TxIndex == 1)
                 poolIt->second.m_currentV2XGrant.m_Cresel--;
               //NS_LOG_DEBUG("Decreasing the reselection counter. Node " << m_rnti);
           //    std::cin.get();              
             }

             SidelinkCommResourcePool::SubframeInfo updatedSF = UnimoreUpdateReservation (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame,
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe, poolIt->second.m_currentV2XGrant.m_RRI/m_slotDuration);

             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame = updatedSF.frameNo;
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe = updatedSF.subframeNo;

             updatedSF = UnimoreUpdateReservation (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationFrame,
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationSubframe, poolIt->second.m_currentV2XGrant.m_RRI/m_slotDuration);

             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationFrame = updatedSF.frameNo;
             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationSubframe = updatedSF.subframeNo;

             poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_EnableReEvaluation = false;

             NS_LOG_INFO("Just updated re-evaluation: SF(" << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationFrame << "," 
             << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationSubframe << ")"); 
             //Re-evaluation should not be updated since it is performed only on selected resources
           }

           NS_LOG_UNCOND("Just updated reservation SF(" << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame << "," 
           << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe << ")");

	   for (std::list<SidelinkCommResourcePool::V2XSidelinkTransmissionInfo>::iterator txIt = poolIt->second.m_v2xTx.begin (); txIt != poolIt->second.m_v2xTx.end (); txIt++) 
	   {		
             txIt->subframe.frameNo++;
	     txIt->subframe.subframeNo++;
           }
           NS_LOG_INFO("poolIt->second.m_currentV2XGrant.m_Cresel: " << poolIt->second.m_currentV2XGrant.m_Cresel);
           if ((poolIt->second.m_currentV2XGrant.m_Cresel == 0) && (poolIt->second.m_currentV2XGrant.m_TxIndex == poolIt->second.m_currentV2XGrant.m_grantTransmissions.size() )) //TODO FIXME 
           {  
             if (!m_rcs && m_evalKeepProb->GetValue() > (1-m_keepProbability))
             {
               NS_LOG_UNCOND("Keep the same resources");
               poolIt->second.m_currentV2XGrant.m_Cresel = GetCresel(poolIt->second.m_currentV2XGrant.m_RRI);
             }
             else
             {
               // Next time higher layers request TB transmission, a new reservation or Scheduling Request will be needed
               poolIt->second.m_V2X_grant_received = false; //grant has expired
               NS_LOG_INFO("Grant has expired");
             }
           }
      //     std::cin.get();  //Pause the program for debugging purposes
         } // else if (poolIt->second.m_currentV2XGrant.m_nextReservedFrame == frameNo && poolIt->second.m_currentV2XGrant.m_nextReservedSubframe == subframeNo)
         else
         {
           NS_LOG_DEBUG("Not yet ready to transmit: SF(" << frameNo << "," << subframeNo << ")");
         }
       } // if (poolIt->second.m_V2X_grant_received && !(*itBsr).second.alreadyUESelected && !(itBsr == m_slBsrReceived.end () || (*itBsr).second.txQueueSize == 0) && aperiodicTraffic) 
       std::list<SidelinkCommResourcePool::V2XSidelinkTransmissionInfo>::iterator allocIter;
       //check if we need to transmit PSCCH and PSSCH
       allocIter = poolIt->second.m_v2xTx.begin();
     
       if (allocIter != poolIt->second.m_v2xTx.end() && allocIter->subframe.frameNo == frameNo && allocIter->subframe.subframeNo  == subframeNo)
       {
         // A UE sends one PSSCH per slot. A flow served after another one in this slot loses its turn:
         // its SCI is not sent and its PDU is dropped, the grant goes on as if it had transmitted
         bool slotTaken = (m_lastSlTxTime == Simulator::Now ());
         m_lastSlTxTime = Simulator::Now ();
         if (slotTaken)
         {
           std::ofstream dropLog;
           dropLog.open (m_outputPath + "MacDropLog.txt", std::ios_base::app);
           dropLog << m_rnti << "," << Simulator::Now ().GetSeconds () << "," << itBsr->second.V2XPacketID << "," << itBsr->second.V2XGenTime
                   << "," << itBsr->second.V2XPdb << "," << itBsr->second.txQueueSize << ",intra-ue-conflict" << "\n";
           dropLog.close ();
         }
         NS_LOG_UNCOND("Now: " << Simulator::Now().GetSeconds()*1000 << " ms: Ok, now I should transmit data, Frame no. " << frameNo << ", Subframe no. " << subframeNo);
	 NistV2XSciListElement_s sci1;
	 sci1.m_rnti = m_rnti;
	 sci1.m_pppp = itBsr->second.V2XPPPP;
         sci1.m_genTime = itBsr->second.V2XGenTime;
         sci1.m_packetID = itBsr->second.V2XPacketID;
         sci1.m_announcedTB = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_announced;
         // The m_validReservation flag triggers the packet drop down at PHY layer. its content is conveyed at PHY layer by the SCI hopping field
         // The hopping field is unused. TODO create a new dedicated SCI field.
         if (m_validReservation)
         {
           sci1.m_hopping = 0x01; 
           NrV2XUeMac::ReservationsStats[m_rnti].TotalTransmissions += 1;
         }
         else
         {
           sci1.m_hopping = 0x00;
         }

         sci1.m_rbStartPssch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbStartPssch;
         sci1.m_rbLenPssch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch;
 	 sci1.m_rbLenPssch_TB = TB_RBs;
         NS_ASSERT_MSG(poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch >= TB_RBs, "Reservation length must be greater than the TB before the transmission");
         sci1.m_rbStartPscch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbStartPscch;
         sci1.m_rbLenPscch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPscch;
	 sci1.m_reservedSubframe.frameNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedFrame;
         sci1.m_reservedSubframe.subframeNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_nextReservedSubframe;

         NrV2XUeMac::ReservationsStats[m_rnti].UnutilizedSubchannelsRatio.push_back((double) (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch - TB_RBs) / poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch);

    //     NS_LOG_INFO("Used RBs = " << TB_RBs << ", reserved RBs = " << poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch <<
    //     ", unused RBs = " << (poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_rbLenPssch - TB_RBs));

         sci1.m_selectionTrigger = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_SelectionTrigger;
          //ReTransmissions stuff
         sci1.m_TxIndex = poolIt->second.m_currentV2XGrant.m_TxIndex;
         sci1.m_TxNumber = poolIt->second.m_currentV2XGrant.m_TxNumber;
         sci1.m_announceNextTxion = false;
         if ((sci1.m_TxIndex < sci1.m_TxNumber) && !(poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_EnableReEvaluation))
         {
           sci1.m_announceNextTxion = true;
           sci1.m_secondSubframe.frameNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_nextReservedFrame;
           sci1.m_secondSubframe.subframeNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_nextReservedSubframe;
           sci1.m_secondRbStartPssch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_rbStartPssch;
           sci1.m_secondRbLenPssch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_rbLenPssch;
           sci1.m_secondRbStartPscch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_rbStartPscch;
           sci1.m_secondRbLenPscch = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_rbLenPscch;

           //Now compute next TB re-transmission SF
           sci1.m_secondReservedSubframe.frameNo = sci1.m_secondSubframe.frameNo;
           sci1.m_secondReservedSubframe.subframeNo = sci1.m_secondSubframe.subframeNo;

           SidelinkCommResourcePool::SubframeInfo updatedSF = UnimoreUpdateReservation (sci1.m_secondReservedSubframe.frameNo, sci1.m_secondReservedSubframe.subframeNo, poolIt->second.m_currentV2XGrant.m_RRI/m_slotDuration);

           sci1.m_secondReservedSubframe.frameNo = updatedSF.frameNo;
           sci1.m_secondReservedSubframe.subframeNo = updatedSF.subframeNo;

           sci1.m_timeDiff = EvaluateSlotsDifference(sci1.m_secondReservedSubframe, sci1.m_reservedSubframe, m_maxPDB/m_slotDuration)*m_slotDuration;
           NS_LOG_DEBUG("Announcing also the re-tranmissions resources. Time offset = " << sci1.m_timeDiff << ", slots difference = " << sci1.m_timeDiff/m_slotDuration);
           poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_announced = true;
           //sci1.m_secondReservedSubframe.frameNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_nextReservedFrame;
           //sci1.m_secondReservedSubframe.subframeNo = poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex+1].m_nextReservedSubframe;
         }

 	 sci1.m_mcs = poolIt->second.m_currentV2XGrant.m_mcs;
	 sci1.m_tbSize = poolIt->second.m_currentV2XGrant.m_tbSize;
	 sci1.m_groupDstId = (poolIt->first & 0xFF);
         if (poolIt->second.m_currentV2XGrant.m_Cresel > 0)
         {
            sci1.m_reservation = poolIt->second.m_currentV2XGrant.m_RRI;
         }
         else
         {
           sci1.m_reservation = 0; // Won't reserve resources
         }
         SidelinkCommResourcePool::SubframeInfo currentSF;
//         SidelinkCommResourcePool::SubframeInfo reservationSF;
         currentSF.frameNo = frameNo -1;  //Current time is always 1 frame and 1 subframe ahead
         currentSF.subframeNo = subframeNo -1;

         currentSF.frameNo ++;
         currentSF.subframeNo ++;
         sci1.m_receivedSubframe.frameNo = currentSF.frameNo;
         sci1.m_receivedSubframe.subframeNo = currentSF.subframeNo;

         sci1.m_reTxIndex = (*allocIter).isThisAReTx;
         sci1.m_CreselRx = poolIt->second.m_currentV2XGrant.m_Cresel;
         Ptr<SciV2XLteControlMessage> msg = Create<SciV2XLteControlMessage> ();

         // Print the MAC debugger counters (for ETSI traffic)
         if (Simulator::Now ().GetSeconds() - NrV2XUeMac::prevPrintTime_reservations > m_savingPeriod)
         {
           NrV2XUeMac::prevPrintTime_reservations = Simulator::Now ().GetSeconds();
           std::ofstream ResLOG; 
           ResLOG.open (m_outputPath + "ReservationsLog.txt", std::ios_base::app);
           for (std::map<uint32_t, ReservationsInfo>::iterator ResIT = NrV2XUeMac::ReservationsStats.begin(); ResIT != NrV2XUeMac::ReservationsStats.end(); ResIT++)
           {
             double AvgUSR = 0;
             for (std::vector<double>::iterator USit = ResIT->second.UnutilizedSubchannelsRatio.begin(); USit != ResIT->second.UnutilizedSubchannelsRatio.end(); USit++)
             {
               AvgUSR += (*USit);
             }  
             if (ResIT->second.UnutilizedSubchannelsRatio.size() > 0)
               AvgUSR /= ResIT->second.UnutilizedSubchannelsRatio.size();
             else
               AvgUSR = -1;

             ResLOG << ResIT->first << "," << Simulator::Now ().GetSeconds() << ","  << AvgUSR << "," << ResIT->second.UnutilizedReservations << "," << ResIT->second.Reservations 
             << "," << ResIT->second.LatencyReselections << "," << ResIT->second.SizeReselections << "," << ResIT->second.CounterReselections << "," << ResIT->second.TotalTransmissions << "\n";

             ResIT->second.UnutilizedSubchannelsRatio.clear();
             ResIT->second.UnutilizedReservations = 0;
             ResIT->second.Reservations = 0;
             ResIT->second.LatencyReselections = 0;
             ResIT->second.SizeReselections = 0;
             ResIT->second.CounterReselections = 0;
             ResIT->second.TotalTransmissions = 0;
           }
           ResLOG.close ();
           //std::cin.get();
         }

         if (!m_updateReservation)
         {
           sci1.m_reservation = 0; // Notify other neighbors that these resource won't be reserved
         }
	 NS_LOG_DEBUG("SCI >> Node ID: " << nodeId << " transmitting packet " << sci1.m_packetID  << " at SF(" << sci1.m_receivedSubframe.frameNo << ", " <<  sci1.m_receivedSubframe.subframeNo << ") Cresel: " << sci1.m_CreselRx << " rbStart PSSCH: " << sci1.m_rbStartPssch << " rbLen PSSCH (reserved): " << sci1.m_rbLenPssch << " rbLen PSSCH (used): " 
         << sci1.m_rbLenPssch_TB << " rbStart PSCCH: " << sci1.m_rbStartPscch << " rbLen PSCCH: " << sci1.m_rbLenPscch << " announcing reservation at SF(" <<  sci1.m_reservedSubframe.frameNo << ", " 
         << sci1.m_reservedSubframe.subframeNo << ") Reservation: " << sci1.m_reservation << " ms. Transmission " << sci1.m_TxIndex << " out of " << sci1.m_TxNumber << ". Announced ? " << sci1.m_announcedTB);
         if (sci1.m_announceNextTxion)
         {
           NS_LOG_DEBUG("SCI >> Node ID: " << nodeId << " also announcing reservation at SF(" << sci1.m_secondSubframe.frameNo << "," << sci1.m_secondSubframe.subframeNo<< ")  rbStart PSSCH: " << 
           sci1.m_secondRbStartPssch << " rbLen PSSCH (reserved): " << sci1.m_secondRbLenPssch << " rbStart PSCCH: " << sci1.m_secondRbStartPscch << " rbLen PSCCH " << sci1.m_secondRbLenPscch);
           NS_LOG_DEBUG("SCI >> Node ID: " << nodeId << " also announcing reservation at SF(" << sci1.m_secondReservedSubframe.frameNo << "," << sci1.m_secondReservedSubframe.subframeNo<< ")  rbStart PSSCH: " << 
           sci1.m_secondRbStartPssch << " rbLen PSSCH (reserved): " << sci1.m_secondRbLenPssch << " rbStart PSCCH: " << sci1.m_secondRbStartPscch << " rbLen PSCCH " << sci1.m_secondRbLenPscch);

         }

      //   if (m_rnti==m_debugNode)
      //   std::cin.get();

   	 msg->SetSci (sci1);
         if (!slotTaken)
         {
           m_uePhySapProvider->SendNistLteControlMessage (msg);
         }
         m_discardPdu = slotTaken;
         // Transmit data
         if (true) //FIXME check if this is the first transmission
         {
           NS_LOG_INFO (this << " New PSSCH transmission");
	   Ptr<PacketBurst> emptyPb = CreateObject <PacketBurst> ();
	   poolIt->second.m_miSlHarqProcessPacket = emptyPb;
           //get the BSR for this pool
	   //if we have data in the queue
	   //find the BSR for that pool (will also give the SidleinkLcIdentifier)
	   std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::iterator itBsr;
           //  NS_ASSERT(m_slBsrReceived.size () < 2);
	   for (itBsr = m_slBsrReceived.begin () ;  itBsr != m_slBsrReceived.end () ; itBsr++)
	   {  
	     if (itBsr->first.dstL2Id == poolIt->first)
	     {   
	       //this is the BSR for the pool 
	       std::map <SidelinkLcIdentifier, NistLcInfo>::iterator it = m_slLcInfoMap.find (itBsr->first);
	       //for sidelink we should never have retxQueueSize since it is unacknowledged mode
	       //we still keep the process similar to uplink to be more generic (and maybe handle
	       //future modifications)
	       if ( ((*itBsr).second.statusPduSize > 0) || ((*itBsr).second.retxQueueSize > 0) || ((*itBsr).second.txQueueSize > 0))
	       {
              	 m_slHasDataToTx = true;
		 m_cmacSapUser->NotifyMacHasSlDataToSend();

		 NS_ASSERT ((*itBsr).second.statusPduSize == 0 && (*itBsr).second.retxQueueSize == 0);
 		 //similar code as uplink transmission
		 uint32_t bytesForThisLc = poolIt->second.m_currentV2XGrant.m_tbSize;  // Notifying the number of bytes that can be transmitted
		 NS_LOG_LOGIC (this << " RNTI " << m_rnti << " Sidelink Tx " << bytesForThisLc << " bytes to LC " << (uint32_t)(*itBsr).first.lcId << " statusQueue " << (*itBsr).second.statusPduSize << " retxQueue " << (*itBsr).second.retxQueueSize << " txQueue " <<  (*itBsr).second.txQueueSize);
                 if (m_oneShotGrant)
                 {
                   NS_FATAL_ERROR("One shot temporarily disabled!");
/*
                   m_oneShotGrant = false; 
                   poolIt->second.m_currentV2XGrant = m_tmpV2XGrant;
                   if (poolIt->second.m_currentV2XGrant.m_Cresel == 0 )
                   { 
                     if (!m_rcs && m_evalKeepProb->GetValue() > (1-m_keepProbability))
                     {
                       NS_LOG_UNCOND("Keep the same resources");
                       std::cin.get();
                       poolIt->second.m_currentV2XGrant.m_Cresel = GetCresel(poolIt->second.m_currentV2XGrant.m_RRI);
                     }
                     else
                     {
                       // Next time higher layers request TB transmission, a new reservation or Scheduling Request will be needed
                       poolIt->second.m_V2X_grant_received = false; //grant has expired
                       NS_LOG_INFO("Grant has expired");
                     }
                   }
                   NS_LOG_DEBUG("Next reservation: SF(" << poolIt->second.m_currentV2XGrant.m_nextReservedFrame << "," << poolIt->second.m_currentV2XGrant.m_nextReservedSubframe << ") with Cresel = " << poolIt->second.m_currentV2XGrant.m_Cresel << ". Valid grant? " << poolIt->second.m_V2X_grant_received);
 */
                 }
             //    std::cin.get();
		 if (((*itBsr).second.statusPduSize > 0) && (bytesForThisLc > (*itBsr).second.statusPduSize))
		 {
                   NS_FATAL_ERROR("This should never happen: if (((*itBsr).second.statusPduSize > 0) && (bytesForThisLc > (*itBsr).second.statusPduSize))");
 		   (*it).second.macSapUser->NotifyTxOpportunity ((*itBsr).second.statusPduSize, 0, 0); 
                   if ( (*itBsr).second.alreadyUESelected)
                   { 
                     (*itBsr).second.alreadyUESelected = false;
                   }
  		   bytesForThisLc -= (*itBsr).second.statusPduSize; //decrement size available for data
		   NS_LOG_DEBUG (this << " serve STATUS " << (*itBsr).second.statusPduSize);
		   (*itBsr).second.statusPduSize = 0;
		 }
		 else
		 {      
		   if ((*itBsr).second.statusPduSize > bytesForThisLc)
		   { 
		     NS_FATAL_ERROR ("Insufficient Tx Opportunity for sending a status message");
 		   }
		 }
		 if ((bytesForThisLc > 7) && (((*itBsr).second.retxQueueSize > 0) || ((*itBsr).second.txQueueSize > 0)))                  // 7 is the min TxOpportunity useful for Rlc
		 {
		   if ((*itBsr).second.retxQueueSize > 0)
		   {
		     NS_LOG_DEBUG (this << " serve retx DATA, bytes " << bytesForThisLc);
                     NS_FATAL_ERROR("This should never happen: if ((*itBsr).second.retxQueueSize > 0)");
		     (*it).second.macSapUser->NotifyTxOpportunity(bytesForThisLc, 0, 0);
		     if ((*itBsr).second.retxQueueSize >= bytesForThisLc)
		     {
		       (*itBsr).second.retxQueueSize -= bytesForThisLc;
		     }
		     else
		     {
		       (*itBsr).second.retxQueueSize = 0;
		     }
		   }
		   else if ((*itBsr).second.txQueueSize > 0)
		   {
		     // minimum RLC overhead due to header
		     uint32_t rlcOverhead = 2;
		     NS_LOG_DEBUG (this << " serve tx DATA, bytes " << bytesForThisLc << ", RLC overhead " << rlcOverhead);
                     if (poolIt->second.m_currentV2XGrant.m_TxIndex < poolIt->second.m_currentV2XGrant.m_grantTransmissions.size())
                     {
                       NS_LOG_INFO("Do not clean the RLC buffer");
                       (*it).second.macSapUser->NotifyTxOpportunity (bytesForThisLc, 0, 1);
                     }
                     else  
                     {
                       NS_LOG_INFO("Clean the RLC buffer");
                       (*it).second.macSapUser->NotifyTxOpportunity (bytesForThisLc, 0, 0);
                     }
                     // added for V2X
                     if ((*itBsr).second.alreadyUESelected)
                     {  
		       NS_LOG_LOGIC("already UE SELECTED");
	               (*itBsr).second.alreadyUESelected = false;
                     }
		     // TS 38.321 5.22.1.4: one grant cycle serves the head SDU of the
		     // queue. Blind retransmission slots (harqId = 1) re-serve the same SDU
		     // (the RLC pushed it back), so the queue bookkeeping is untouched. On
		     // the last slot (harqId = 0) the head SDU is consumed for good: account
		     // exactly the bytes it occupied. For single-SDU queues servedBytes equals
		     // txQueueSize and the queue clears exactly as before; with queued SDUs
		     // the remainder stays reported until the RLC re-reports it.
		     if (poolIt->second.m_currentV2XGrant.m_TxIndex < poolIt->second.m_currentV2XGrant.m_grantTransmissions.size())
		     {
		       poolIt->second.m_currentV2XGrant.m_TxIndex += 1;
		       NS_LOG_INFO("Not clearing the txQueue, there is a blind re-transmission " << (*itBsr).second.txQueueSize);
		     }
		     else
		     {
		       uint32_t servedBytes = std::min (bytesForThisLc - rlcOverhead, (*itBsr).second.txQueueSize);
		       if ((*itBsr).second.V2XPacketSize > 0)
		         {
		           servedBytes = std::min ((uint32_t) ((*itBsr).second.V2XPacketSize + rlcOverhead), (*itBsr).second.txQueueSize);
		         }
		       poolIt->second.m_currentV2XGrant.m_TxIndex = 1;
		       (*itBsr).second.txQueueSize = ((*itBsr).second.txQueueSize > servedBytes) ? ((*itBsr).second.txQueueSize - servedBytes) : 0;
		       NS_LOG_INFO("Last tx of the reservation: served " << servedBytes << " B, remaining queue " << (*itBsr).second.txQueueSize);
		     }
		   }
		 } //end if ((bytesForThisLc > 7..
		 else
		 {
		   if ( ((*itBsr).second.retxQueueSize > 0) || ((*itBsr).second.txQueueSize > 0))
		   {
		     if (poolIt->second.m_pool->GetSchedulingType() == SidelinkCommResourcePool::SCHEDULED)
		     {
		       // resend BSR info for updating eNB peer MAC
		       m_freshSlBsr = true;
                       NS_FATAL_ERROR("This should never happen"); 
		     }
		   }
		 }
		 NS_LOG_LOGIC (this << " RNTI " << m_rnti << " Sidelink Tx " << bytesForThisLc << " new queues " << (uint32_t)(*it).first.lcId << " statusQueue " << (*itBsr).second.statusPduSize << " retxQueue " << (*itBsr).second.retxQueueSize << " txQueue " <<  (*itBsr).second.txQueueSize);
	       } // end if ( ((*itBsr).second.statusPduSize > 0) || ((*itBsr).second.retxQueueSize >0) || ((*itBsr).second.txQueueSize > 0))
	       break;
	     } // end if (itBsr->first.dstL2Id == poolIt->first)
           } // end for (itBsr = m_slBsrReceived.begin () ;  itBsr != m_slBsrReceived.end () ; itBsr++)
//           if (m_rnti == 2)
//             std::cin.get();
	 } //end if (true)
	 else
	 {
           NS_FATAL_ERROR("This should never happen");
	 }
	 m_discardPdu = false;
	 poolIt->second.m_v2xTx.erase (allocIter); //clear the transmission
       }// end if (allocIter != poolIt->second.m_v2xTx.end() && (*allocIter).subframe.frameNo == frameNo && (*allocIter).subframe.subframeNo  == subframeNo)

     } // end if ( IsV2XEnabled() )
     else
     {   
       NS_ASSERT_MSG(false,"Non-V2X enabled pool!"); 
     }
  }

}

double
NrV2XUeMac::GetPriorityThresholdOffset (uint8_t rxPriority, uint8_t txPriority) const
{
  if (!m_priorityAwareSensing || rxPriority == 0 || txPriority == 0)
    {
      return 0.0;
    }
  NS_ASSERT_MSG (rxPriority <= 8 && txPriority <= 8, "SL priorities go from 1 to 8");
  if (m_thresRsrpList.size () == 64)
    {
      // TS 38.214 8.1.4 step 3: field i = p_i + (p_j - 1) * 8 (1-based), p_i received, p_j own
      return m_thresRsrpList[(txPriority - 1) * 8 + (rxPriority - 1)] - m_rsrpThreshold;
    }
  // A reservation of lower priority (larger value) than the own packet is easier to reuse
  return m_priorityThresholdStep * ((double) rxPriority - (double) txPriority);
}

double
NrV2XUeMac::GetSizeThreshold (uint8_t txPriority) const
{
  if (!m_priorityAwareSensing || txPriority == 0 || m_sizeThresholdList.size () != 8)
    {
      return m_sizeThreshold;
    }
  return m_sizeThresholdList[txPriority - 1];
}

static std::vector<double>
ParseDoubleList (const std::string &text)
{
  std::vector<double> values;
  std::stringstream stream (text);
  std::string token;
  while (std::getline (stream, token, ','))
    {
      if (token.find_first_not_of (" ") != std::string::npos)
        {
          values.push_back (std::stod (token));
        }
    }
  return values;
}

void
NrV2XUeMac::SetThresRsrpList (std::string list)
{
  m_thresRsrpList = ParseDoubleList (list);
  if (!m_thresRsrpList.empty () && m_thresRsrpList.size () != 64)
    {
      NS_FATAL_ERROR ("ThresRsrpList needs 64 values, got " << m_thresRsrpList.size ());
    }
}

std::string
NrV2XUeMac::GetThresRsrpList (void) const
{
  std::ostringstream out;
  for (std::size_t i = 0; i < m_thresRsrpList.size (); ++i)
    {
      out << (i ? "," : "") << m_thresRsrpList[i];
    }
  return out.str ();
}

void
NrV2XUeMac::SetSizeThresholdList (std::string list)
{
  m_sizeThresholdList = ParseDoubleList (list);
  if (!m_sizeThresholdList.empty () && m_sizeThresholdList.size () != 8)
    {
      NS_FATAL_ERROR ("SizeThresholdList needs 8 values, got " << m_sizeThresholdList.size ());
    }
}

std::string
NrV2XUeMac::GetSizeThresholdList (void) const
{
  std::ostringstream out;
  for (std::size_t i = 0; i < m_sizeThresholdList.size (); ++i)
    {
      out << (i ? "," : "") << m_sizeThresholdList[i];
    }
  return out.str ();
}

bool
NrV2XUeMac::IsPreempted (SidelinkCommResourcePool::SubframeInfo currentSF, SidelinkCommResourcePool::SubframeInfo checkSF, uint16_t csrStart, uint16_t L_SubCh, double T_2, double threshold, uint8_t txPriority, uint32_t *preemptingUe, double rriTx, uint32_t periods)
{
  // Step 6 (c): the resource and its next periods, j = 0 .. Cresel - 1, as in Mode2Step1
  std::vector<SidelinkCommResourcePool::SubframeInfo> ownSlots;
  uint32_t ownRriSlots = rriTx / m_slotDuration;
  for (uint32_t j = 0; j < std::max ((uint32_t) 1, periods); ++j)
    {
      SidelinkCommResourcePool::SubframeInfo sf;
      sf.subframeNo = (checkSF.subframeNo + j * ownRriSlots) % 10;
      sf.frameNo = (checkSF.frameNo + (checkSF.subframeNo + j * ownRriSlots) / 10) % 1024;
      ownSlots.push_back (sf);
      if (ownRriSlots == 0)
        {
          break;
        }
    }
  NS_LOG_FUNCTION (this);
  if (txPriority <= 1)
    {
      return false; // nothing has a higher priority than 1
    }
  uint8_t limit = txPriority;
  if (m_preemptionPriority > 0)
    {
      limit = std::min (limit, m_preemptionPriority);
    }
  uint16_t Tproc0 = GetTproc0 (m_numerologyIndex);
  for (uint16_t csr = csrStart; csr < csrStart + L_SubCh; ++csr)
    {
      std::map <uint16_t, std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> > >::iterator sensedIt = m_sensedReservedCSRMap.find (csr);
      if (sensedIt == m_sensedReservedCSRMap.end ())
        {
          continue;
        }
      for (std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> >::iterator sfIt = sensedIt->second.begin (); sfIt != sensedIt->second.end (); ++sfIt)
        {
          uint32_t age = SubtractFrames (currentSF.frameNo, sfIt->first.frameNo, currentSF.subframeNo, sfIt->first.subframeNo);
          if (age <= Tproc0)
            {
              continue; // received too late to be processed, as in step 5
            }
          for (std::vector<ReservedCSR>::iterator res = sfIt->second.begin (); res != sfIt->second.end (); ++res)
            {
              if (res->priority == 0 || res->priority >= limit || res->nodeId == m_rnti)
                {
                  continue;
                }
              if (res->psschRsrpDb < threshold + GetPriorityThresholdOffset (res->priority, txPriority))
                {
                  continue;
                }
              // The slots this reservation announces, projected as in step 5
              uint16_t rriSlots = res->RRI / m_slotDuration;
              uint16_t Q = 1;
              if ((age <= rriSlots) && (res->RRI < T_2) && !res->isReTx)
                {
                  Q = std::ceil ((float) T_2 / res->RRI);
                }
              for (uint16_t q = 1; q <= Q; ++q)
                {
                  SidelinkCommResourcePool::SubframeInfo reserved;
                  reserved.subframeNo = (sfIt->first.subframeNo + q * rriSlots) % 10;
                  reserved.frameNo = (sfIt->first.frameNo + (sfIt->first.subframeNo + q * rriSlots) / 10) % 1024;
                  if (std::find (ownSlots.begin (), ownSlots.end (), reserved) != ownSlots.end ())
                    {
                      *preemptingUe = res->nodeId;
                      return true;
                    }
                }
            }
        }
    }
  return false;
}

void
NrV2XUeMac::CheckPreemption (SidelinkCommResourcePool::SubframeInfo currentSF, std::map <uint32_t, PoolInfo>::iterator IT, NistLteMacSapProvider::NistReportBufferNistStatusParameters pktParams)
{
  NS_LOG_FUNCTION (this);
  V2XSidelinkGrant grant = IT->second.m_currentV2XGrant;
  currentSF.frameNo--;
  currentSF.subframeNo--;

  SidelinkCommResourcePool::SubframeInfo genTimeSF = SimulatorTimeToSubframe (Seconds (pktParams.V2XGenTime), m_slotDuration);
  double elapsed = SubtractFrames (currentSF.frameNo+1, genTimeSF.frameNo, currentSF.subframeNo+1, genTimeSF.subframeNo) * m_slotDuration;
  double newPDB = pktParams.V2XPdb - elapsed;
  // Same cap as V2XSelectResources: the sensing windows of this
  // implementation are bounded by m_maxPDB (110 ms).
  newPDB = std::min (newPDB, (double) (m_maxPDB - 1));
  if (newPDB < 2 * m_slotDuration)
    {
      return;
    }
  uint16_t L_SubCh = (uint32_t) grant.m_grantTransmissions[grant.m_TxIndex].m_rbLenPssch / m_nsubCHsize;
  uint16_t NSubCh = std::floor (m_BW_RBs / m_nsubCHsize);

  std::vector<uint16_t> toChange, ok;
  for (std::map<uint16_t, V2XSchedulingInfo>::iterator tx = grant.m_grantTransmissions.begin (); tx != grant.m_grantTransmissions.end (); ++tx)
    {
      ok.push_back (tx->first);
    }
  uint16_t index = grant.m_TxIndex;
  SidelinkCommResourcePool::SubframeInfo checkSF;
  checkSF.frameNo = grant.m_grantTransmissions[index].m_nextReservedFrame - 1;
  checkSF.subframeNo = grant.m_grantTransmissions[index].m_nextReservedSubframe - 1;
  uint16_t csrStart = grant.m_grantTransmissions[index].m_rbStartPssch / m_nsubCHsize;
  uint32_t preemptingUe = 0;
  // The threshold that counts is the one after the 3 dB steps of the selection procedure that
  // would run now, and the steps only raise it. A resource that nothing pre-empts at the starting
  // threshold is safe at the final one too: run the whole procedure only when the cheap test hits
  bool preempted = IsPreempted (currentSF, checkSF, csrStart, L_SubCh, newPDB, m_rsrpThreshold, pktParams.V2XPPPP, &preemptingUe,
                                grant.m_RRI, grant.m_Cresel);
  if (preempted)
    {
      std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Sa = SelectionWindow (currentSF, (uint32_t)((newPDB-m_slotDuration)/m_slotDuration +1), NSubCh - L_SubCh + 1);
      uint32_t iterations = 0, nCSR;
      double threshold = m_rsrpThreshold;
      Mode2Step1 (Sa, currentSF, grant, newPDB, NSubCh, L_SubCh, &iterations, &threshold, &nCSR, m_UMHvariant);
      threshold -= 3; // Mode2Step1 steps once more after its last pass
      preempted = IsPreempted (currentSF, checkSF, csrStart, L_SubCh, newPDB, threshold, pktParams.V2XPPPP, &preemptingUe,
                               grant.m_RRI, grant.m_Cresel);
    }
  if (preempted)
    {
      NS_LOG_INFO ("UE " << m_rnti << ": resource at SF(" << checkSF.frameNo << "," << checkSF.subframeNo << ") pre-empted by UE " << preemptingUe);
      toChange.push_back (index);
      ok.erase (std::find (ok.begin (), ok.end (), index));
      IT->second.m_currentV2XGrant = V2XChangeResources (IT->second.m_currentV2XGrant, toChange, ok, currentSF.frameNo+1, currentSF.subframeNo+1, newPDB+m_slotDuration, pktParams.V2XPacketSize, pktParams.V2XReservationSize, PREEMPTION);
      IT->second.m_V2X_grant_fresh = true;
    }

  UeReEvaluationInfo record;
  record.nodeId = m_rnti;
  record.time = Simulator::Now ().GetSeconds ();
  record.checkedTxIndex = index;
  record.ReEvalSF = currentSF;
  record.LastReEvalSF.frameNo = grant.m_grantTransmissions[index].m_ReEvaluationFrame;
  record.LastReEvalSF.subframeNo = grant.m_grantTransmissions[index].m_ReEvaluationSubframe;
  record.CheckSF = checkSF;
  record.CheckCSR = csrStart;
  record.freshGrant = IT->second.m_V2X_grant_fresh;
  record.packetID = pktParams.V2XPacketID;
  record.reSelection = preempted;
  record.reSelectionType = 1; // pre-emption
  record.priority = pktParams.V2XPPPP;
  NrV2XUeMac::ReEvaluationStats.push_back (record);
  FlushReEvaluationStats (false);
}

void
NrV2XUeMac::FlushReEvaluationStats (bool force)
{
   if (force || Simulator::Now ().GetSeconds() - NrV2XUeMac::prevPrintTime_reEvaluation > m_savingPeriod)
   {
     NrV2XUeMac::prevPrintTime_reEvaluation = Simulator::Now ().GetSeconds();
     //Check if the UE is within the central 2km
     std::ofstream ReEvalFile;
     ReEvalFile.open (m_outputPath + "ReEvaluationsLog.txt", std::ios_base::app);
     for (std::vector<UeReEvaluationInfo>::iterator reEvalIT = NrV2XUeMac::ReEvaluationStats.begin(); reEvalIT != NrV2XUeMac::ReEvaluationStats.end(); reEvalIT++)
     {
       ReEvalFile << (int) reEvalIT->freshGrant << "," << reEvalIT->nodeId << "," << reEvalIT->time << "," << reEvalIT->packetID  << "," << reEvalIT->checkedTxIndex << "," << reEvalIT->ReEvalSF.frameNo+1 << "," << reEvalIT->ReEvalSF.subframeNo+1 << "," << reEvalIT->LastReEvalSF.frameNo << "," 
       << reEvalIT->LastReEvalSF.subframeNo  << "," << reEvalIT->CheckCSR << "," << reEvalIT->CheckSF.frameNo+1 << "," << reEvalIT->CheckSF.subframeNo+1 << "," << (int) reEvalIT->reSelection << "," << reEvalIT->reSelectionType << "," << (int) reEvalIT->priority << "\n";
     }
     ReEvalFile.close();

  /*   std::ofstream ReEvalFileEXT;
     ReEvalFileEXT.open (m_outputPath + "ReEvaluationsLog_EXT.txt", std::ios_base::app);
     for (std::vector<UeReEvaluationInfo>::iterator reEvalIT = NrV2XUeMac::ReEvaluationStats.begin(); reEvalIT != NrV2XUeMac::ReEvaluationStats.end(); reEvalIT++)
     {
       if (reEvalIT->freshGrant)
         ReEvalFileEXT << "Fresh grant, ";
       else
         ReEvalFileEXT << "Non-fresh grant, "; 
       ReEvalFileEXT << "UE " << reEvalIT->nodeId << ", Re-evaluation now: " << reEvalIT->time << ", packet " << reEvalIT->packetID << " @ tx index " << reEvalIT->checkedTxIndex << " at SF(" << reEvalIT->ReEvalSF.frameNo+1 << "," << reEvalIT->ReEvalSF.subframeNo+1 << "). Last re-evaluation at SF(" 
       << reEvalIT->LastReEvalSF.frameNo  << "," << reEvalIT->LastReEvalSF.subframeNo  << "). Checking CSR index " << reEvalIT->CheckCSR << " at SF(" << reEvalIT->CheckSF.frameNo+1 << "," << reEvalIT->CheckSF.subframeNo+1 << "):";
       if (reEvalIT->reSelection)
         ReEvalFileEXT << " CHANGE!" << std::endl;
       else
         ReEvalFileEXT << " don't change!" << std::endl;
     }
     ReEvalFileEXT.close();  */

     NrV2XUeMac::ReEvaluationStats.clear();
   }
}

uint16_t
NrV2XUeMac::TransmissionsPerTb (void) const
{
  if (m_txPerTb > 0)
    {
      return m_txPerTb;
    }
  return m_EnableReTx ? 2 : 1;
}

void
NrV2XUeMac::SetAnnouncements (std::map<uint16_t, V2XSchedulingInfo> &transmissions, uint16_t fromIndex)
{
  for (std::map<uint16_t, V2XSchedulingInfo>::iterator t = transmissions.begin (); t != transmissions.end (); ++t)
    {
      if (t->first < fromIndex || t->second.m_announced)
        {
          continue;
        }
      if (t->first == 1)
        {
          t->second.m_EnableReEvaluation = true;
          continue;
        }
      const V2XSchedulingInfo &previous = transmissions[t->first - 1];
      SidelinkCommResourcePool::SubframeInfo a, b;
      a.frameNo = previous.m_nextReservedFrame;
      a.subframeNo = previous.m_nextReservedSubframe;
      b.frameNo = t->second.m_nextReservedFrame;
      b.subframeNo = t->second.m_nextReservedSubframe;
      // the SCI of the previous transmission announces this one when it is less than 32 slots later
      t->second.m_EnableReEvaluation = EvaluateSlotsDifference (a, b, m_maxPDB/m_slotDuration) >= 32;
    }
}

std::map<uint16_t, NrV2XUeMac::V2XSchedulingInfo>
NrV2XUeMac::SelectExtraTransmissions (const std::vector<CandidateCSRl2> &candidates, const V2XSchedulingInfo &first,
                                      SidelinkCommResourcePool::SubframeInfo firstSF, uint16_t count,
                                      SidelinkCommResourcePool::SubframeInfo currentSF, uint16_t nbRbPssch, uint16_t nbRbPscch,
                                      reselectionTrigger trigger)
{
  if (count > 3)
    {
      NS_FATAL_ERROR ("At most 3 transmissions per TB (sl-MaxNumPerReserve)");
    }
  Ptr<UniformRandomVariable> pick = CreateObject<UniformRandomVariable> ();
  std::vector<V2XSchedulingInfo> chosen (1, first);
  std::vector<SidelinkCommResourcePool::SubframeInfo> slots (1, firstSF);
  for (uint16_t k = 1; k < count; ++k)
    {
      std::vector<CandidateCSRl2> near, anywhere;
      for (std::vector<CandidateCSRl2>::const_iterator c = candidates.begin (); c != candidates.end (); ++c)
        {
          if (std::find (slots.begin (), slots.end (), c->subframe) != slots.end ())
            continue;
          anywhere.push_back (*c);
          bool inWindow = true; // within 32 slots of every transmission already chosen
          for (std::vector<SidelinkCommResourcePool::SubframeInfo>::const_iterator t = slots.begin (); t != slots.end () && inWindow; ++t)
            inWindow = EvaluateSlotsDifference (*t, c->subframe, m_maxPDB/m_slotDuration) < 32;
          if (inWindow)
            near.push_back (*c);
        }
      // As with one retransmission: within 32 slots of the first if possible, anywhere otherwise
      std::vector<CandidateCSRl2> &from = near.empty () ? anywhere : near;
      if (from.empty ())
        {
          NS_LOG_INFO ("UE " << m_rnti << ": no slot left for transmission " << k + 1 << " of the TB");
          break;
        }
      CandidateCSRl2 c = from[pick->GetInteger (0, from.size () - 1)];
      V2XSchedulingInfo t = first;
      t.m_rbLenPssch = nbRbPssch;
      t.m_rbLenPscch = nbRbPscch;
      t.m_nextReservedSubframe = c.subframe.subframeNo + 1;
      t.m_nextReservedFrame = c.subframe.frameNo + 1;
      t.m_rbStartPscch = c.CSRIndex * m_nsubCHsize;
      t.m_rbStartPssch = c.CSRIndex * m_nsubCHsize;
      SidelinkCommResourcePool::SubframeInfo reEvaluation = ComputeReEvaluationFrame (t.m_nextReservedFrame, t.m_nextReservedSubframe);
      t.m_ReEvaluationFrame = reEvaluation.frameNo;
      t.m_ReEvaluationSubframe = reEvaluation.subframeNo;
      t.m_SelectionTrigger = trigger;
      t.m_announced = false;
      chosen.push_back (t);
      slots.push_back (c.subframe);
    }
  std::sort (chosen.begin (), chosen.end (), [&currentSF] (const V2XSchedulingInfo &a, const V2XSchedulingInfo &b)
             { return SubtractFrames (a.m_nextReservedFrame - 1, currentSF.frameNo, a.m_nextReservedSubframe - 1, currentSF.subframeNo)
                      < SubtractFrames (b.m_nextReservedFrame - 1, currentSF.frameNo, b.m_nextReservedSubframe - 1, currentSF.subframeNo); });
  std::map<uint16_t, V2XSchedulingInfo> transmissions;
  for (std::size_t k = 0; k < chosen.size (); ++k)
    {
      transmissions[k + 1] = chosen[k];
      transmissions[k + 1].m_EnableReEvaluation = true;
    }
  SetAnnouncements (transmissions, 1);
  return transmissions;
}

uint8_t
NrV2XUeMac::PendingPriority (uint32_t dstL2Id) const
{
  for (std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::const_iterator it = m_slBsrReceived.begin ();
       it != m_slBsrReceived.end (); ++it)
    {
      if (it->first.dstL2Id == dstL2Id && it->second.txQueueSize > 0)
        {
          return it->second.V2XPPPP == 0 ? 9 : it->second.V2XPPPP;
        }
    }
  return 10;
}

std::set<uint32_t>
NrV2XUeMac::SiblingReservedSlots (uint32_t dstL2Id)
{
  std::set<uint32_t> slots;
  for (std::map <uint32_t, PoolInfo>::iterator pool = m_sidelinkTxPoolsMap.begin (); pool != m_sidelinkTxPoolsMap.end (); ++pool)
    {
      if (pool->first == dstL2Id || !pool->second.m_V2X_grant_received)
        {
          continue;
        }
      const V2XSidelinkGrant &grant = pool->second.m_currentV2XGrant;
      uint32_t rriSlots = grant.m_RRI / m_slotDuration;
      uint32_t periods = std::max ((uint32_t) 1, (uint32_t) grant.m_Cresel);
      for (std::map<uint16_t, V2XSchedulingInfo>::const_iterator tx = grant.m_grantTransmissions.begin (); tx != grant.m_grantTransmissions.end (); ++tx)
        {
          // Grants hold 1-based frame and subframe numbers
          uint32_t base = (tx->second.m_nextReservedFrame - 1) * 10 + (tx->second.m_nextReservedSubframe - 1);
          for (uint32_t k = 0; k < periods; ++k)
            {
              slots.insert ((base + k * rriSlots) % 10240);
            }
        }
    }
  return slots;
}

static void
WriteMacDropLog (const std::string &outputPath, uint16_t rnti,
                 const NistLteMacSapProvider::NistReportBufferNistStatusParameters &bsr,
                 const std::string &reason)
{
  std::ofstream dropLog;
  dropLog.open (outputPath + "MacDropLog.txt", std::ios_base::app);
  dropLog << rnti << "," << Simulator::Now ().GetSeconds () << "," << bsr.V2XPacketID << "," << bsr.V2XGenTime
          << "," << bsr.V2XPdb << "," << bsr.txQueueSize << "," << reason << "\n";
  dropLog.close ();
}

void
NrV2XUeMac::DiscardQueuedPacket (std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::iterator itBsr, const std::string &reason)
{
  NS_LOG_FUNCTION (this << reason);
  std::map <SidelinkLcIdentifier, NistLcInfo>::iterator lcIt = m_slLcInfoMap.find (itBsr->first);
  NS_ASSERT (lcIt != m_slLcInfoMap.end ());
  WriteMacDropLog (m_outputPath, m_rnti, itBsr->second, reason);
  uint32_t bytes = itBsr->second.txQueueSize + 10; // room for the RLC header
  // The RLC hands the PDU to DoTransmitPdu, which throws it away while m_discardPdu is set
  m_discardPdu = true;
  lcIt->second.macSapUser->NotifyTxOpportunity (bytes, 0, 0);
  m_discardPdu = false;
  itBsr->second.txQueueSize = 0;
  itBsr->second.alreadyUESelected = false;
}

void
NrV2XUeMac::DoAddSlDestination (uint32_t destination)
{
	std::list <uint32_t>::iterator it;
	for (it = m_sidelinkDestinations.begin (); it != m_sidelinkDestinations.end ();it++) {
		if ((*it) == destination) {
			break;
		}
	}
	if (it == m_sidelinkDestinations.end ()) {
		//did not find it, so insert
		m_sidelinkDestinations.push_back (destination);
	}
}


void
NrV2XUeMac::DoRemoveSlDestination (uint32_t destination)
{
	std::list <uint32_t>::iterator it = m_sidelinkDestinations.begin ();
	while (it != m_sidelinkDestinations.end ()) {
		if ((*it) == destination) {
			m_sidelinkDestinations.erase (it);
			break;//leave the loop
		}
		it++;
	}
}

void
NrV2XUeMac::DoNotifyChangeOfTiming(uint32_t frameNo, uint32_t subframeNo)
{
	NS_LOG_FUNCTION (this);

	//there is a delay between the MAC scheduling and the transmission so we assume that we are ahead
	subframeNo += UL_PUSCH_TTIS_DELAY;
	if (subframeNo > 10)
	{
		++frameNo;
		if (frameNo > 1024)
			frameNo = 1;
		subframeNo -= 10;
	}

	std::map <uint32_t, PoolInfo>::iterator poolIt;
	for (poolIt = m_sidelinkTxPoolsMap.begin() ; poolIt != m_sidelinkTxPoolsMap.end() ; poolIt++)
	{
		poolIt->second.m_currentScPeriod = poolIt->second.m_pool->GetCurrentScPeriod (frameNo, subframeNo);
		poolIt->second.m_nextScPeriod = poolIt->second.m_pool->GetNextScPeriod (poolIt->second.m_currentScPeriod.frameNo, poolIt->second.m_currentScPeriod.subframeNo);
		//adjust because scheduler starts with frame/subframe = 1
		poolIt->second.m_nextScPeriod.frameNo++;
		poolIt->second.m_nextScPeriod.subframeNo++;
		NS_LOG_INFO (this << " Adapting the period for pool of group " << poolIt->first << ". Next period at " << poolIt->second.m_nextScPeriod.frameNo << "/" << poolIt->second.m_nextScPeriod.subframeNo);
	}
}

void
NrV2XUeMac::DoReportPsschRsrp (Time time, uint16_t rbStart, uint16_t rbLen, double rsrpDb)
{
  

  PsschRsrp rsrpStruct;
  rsrpStruct.rbStart = rbStart;
  rsrpStruct.rbStart = rbLen;
  rsrpStruct.psschRsrpDb = rsrpDb;

  m_PsschRsrpMap.insert (std::pair<Time,PsschRsrp> (time, rsrpStruct)); 
  
  NS_LOG_INFO("NrV2XUeMac::DoReportPsschRsrp at time: " << time.GetSeconds () << " s, rbStart PSSCH: " << (int)rbStart << ", rbLen PSSCH: " << rbLen << ", PSSCH-RSRP: " << rsrpDb << "dB, List length: " << m_PsschRsrpMap.size ());   

}

void
NrV2XUeMac::DoReportPsschRsrpReservation (Time time, uint16_t rbStart, uint16_t rbLen, double rsrpDb, SidelinkCommResourcePool::SubframeInfo receivedSubframe, SidelinkCommResourcePool::SubframeInfo reservedSubframe, uint32_t CreselRx, uint32_t nodeId, double RRI, bool isReTx, bool isSameTB, uint8_t priority)
{
  NS_LOG_FUNCTION(this);

 reservedSubframe.frameNo = reservedSubframe.frameNo -1;
 reservedSubframe.subframeNo = reservedSubframe.subframeNo -1;

 receivedSubframe.frameNo = receivedSubframe.frameNo -1;
 receivedSubframe.subframeNo = receivedSubframe.subframeNo -1;

 if (!m_randomSelection)
 { 
//    bool debug = false;
    bool useCreselRx = true;

    ReservedCSR newSensedReservedCSR;
    newSensedReservedCSR.psschRsrpDb = rsrpDb;
    newSensedReservedCSR.reservationTime = time;
    newSensedReservedCSR.nodeId = nodeId;
    newSensedReservedCSR.RRI = RRI;
    newSensedReservedCSR.reservedSF.frameNo = reservedSubframe.frameNo;
    newSensedReservedCSR.reservedSF.subframeNo = reservedSubframe.subframeNo;
    newSensedReservedCSR.isReTx = isReTx;
    newSensedReservedCSR.isSameTB = isSameTB;
    newSensedReservedCSR.priority = priority;

    if (useCreselRx)
    {
   //    newSensedReservedCSR.CreselRx = CreselRx + 1;
        newSensedReservedCSR.CreselRx = CreselRx;
       //newSensedReservedCSR.CreselRx = 10;
    }
    else 
    {
       newSensedReservedCSR.CreselRx = 1;     
    }
  

    NS_LOG_DEBUG("Reserved SF(" <<  reservedSubframe.frameNo << "," <<  reservedSubframe.subframeNo << "), RBs from " << rbStart << " to " << rbStart+rbLen-1);
    NS_LOG_DEBUG("Is this a re-tx? " << isReTx << ", is this for the same TB? " << isSameTB);

    std::vector <int> CSRindex;
    for (uint16_t j = 0; j < rbLen/m_nsubCHsize; j++)
      CSRindex.push_back(rbStart/m_nsubCHsize + j);

    NS_LOG_DEBUG("Received SF(" <<  receivedSubframe.frameNo << "," <<  receivedSubframe.subframeNo << "), RBs from " << rbStart << " to " << rbStart+rbLen-1);
    for (std::vector <int>::iterator CSRindexIT = CSRindex.begin(); CSRindexIT != CSRindex.end(); CSRindexIT++)
    {
      std::map <uint16_t, std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> > >::iterator mapIt = m_sensedReservedCSRMap.find (*CSRindexIT);
      newSensedReservedCSR.rbStart = *CSRindexIT * m_nsubCHsize;
      newSensedReservedCSR.rbLen = m_nsubCHsize;
      if (mapIt != m_sensedReservedCSRMap.end ())
      {
        //CSR index already exists
        std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> >::iterator frameInfoIt = mapIt->second.find(receivedSubframe);
        if (frameInfoIt != mapIt->second.end())
        {
          NS_LOG_INFO("This SF already exists. Push back the new reservation");
          frameInfoIt->second.push_back(newSensedReservedCSR);
       //   std::cin.get();
        }
        else
          (*mapIt).second.insert (std::pair<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR> > (receivedSubframe, {newSensedReservedCSR}));
      }
      else 
      {
        // CSR index not found: create it
        std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR>> value;
        value.insert (std::pair<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR>> (receivedSubframe, {newSensedReservedCSR}));
        m_sensedReservedCSRMap.insert (std::pair<uint16_t,std::map<SidelinkCommResourcePool::SubframeInfo, std::vector<ReservedCSR>> > (*CSRindexIT,value));    
      }
    }
 } // end if (!m_randomselection)
//std::cin.get();
}

void
NrV2XUeMac::DoStoreTxInfo (SidelinkCommResourcePool::SubframeInfo subframe, uint16_t rbStart, uint16_t rbLen)
{

  NS_LOG_DEBUG("Storing transmission information");

  subframe.subframeNo = subframe.subframeNo -1 ;
  subframe.frameNo = subframe.frameNo -1;

   //Calculate the CSR index
  uint16_t RBperCSR = m_nsubCHsize * m_L_SubCh;
  uint16_t CSRindex = rbStart / RBperCSR;
  CSRindex = (uint16_t) rbStart / m_nsubCHsize;

  m_pastTxUnimore.push_back(std::pair<Time,SidelinkCommResourcePool::SubframeInfo> (Simulator::Now(),subframe));

  std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator mapIt = m_pastTxMap.find (CSRindex);
  if (mapIt != m_pastTxMap.end ())
          {
             
             // this is the right CSR index
             (*mapIt).second.push_back (subframe);
          }
        else 
         {
              // CSR index not found: create it
              std::list<SidelinkCommResourcePool::SubframeInfo> value;
              value.push_back (subframe);
              m_pastTxMap.insert (std::pair<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > (CSRindex,value));
              
         }

}


void
NrV2XUeMac::ReEvaluateResources (SidelinkCommResourcePool::SubframeInfo currentSF, std::map <uint32_t, PoolInfo>::iterator IT, NistLteMacSapProvider::NistReportBufferNistStatusParameters pktParams)
{
   NS_LOG_FUNCTION(this);
   V2XSidelinkGrant currentV2Xgrant = IT->second.m_currentV2XGrant;

   currentSF.frameNo--;
   currentSF.subframeNo--;

   std::vector <uint16_t> GrantsToCheck, GrantsToChange, GrantsOK;
   NS_LOG_INFO("Number of transmissions = " << currentV2Xgrant.m_grantTransmissions.size() << ", current index = " << currentV2Xgrant.m_TxIndex);
   if (currentV2Xgrant.m_TxIndex < currentV2Xgrant.m_grantTransmissions.size()) //Works only with 2 Txions/TB
   {
     GrantsToCheck.push_back(currentV2Xgrant.m_TxIndex);
     if (!(currentV2Xgrant.m_grantTransmissions[currentV2Xgrant.m_TxIndex+1].m_EnableReEvaluation) || (m_allSlotsReEvaluation)) 
     {
       GrantsToCheck.push_back(currentV2Xgrant.m_TxIndex+1);
     }
     else
     {
       GrantsOK.push_back(currentV2Xgrant.m_TxIndex+1); //Case for distance larger than 32 slots
     }
   }
   else
   {
     GrantsToCheck.push_back(currentV2Xgrant.m_TxIndex);
   }

   for (std::vector <uint16_t>::iterator ItIt = GrantsToCheck.begin(); ItIt != GrantsToCheck.end(); ItIt++)
   {
     NS_LOG_INFO("Checking grant index " << *ItIt); 
   }
//   std::cin.get();
//poolIt->second.m_currentV2XGrant.m_grantTransmissions[poolIt->second.m_currentV2XGrant.m_TxIndex].m_ReEvaluationSubframe

   NS_LOG_DEBUG("Now: UE " << m_rnti << " and grant " << currentV2Xgrant.m_TxIndex << " out of "  << currentV2Xgrant.m_grantTransmissions.size() << " at SF(" << currentSF.frameNo + 1 << "," << currentSF.subframeNo + 1 
   << "). Last Re-evaluation at SF(" << currentV2Xgrant.m_grantTransmissions[currentV2Xgrant.m_TxIndex].m_ReEvaluationFrame << "," << currentV2Xgrant.m_grantTransmissions[currentV2Xgrant.m_TxIndex].m_ReEvaluationSubframe << ")");
  
   SidelinkCommResourcePool::SubframeInfo genTimeSF;
   genTimeSF = SimulatorTimeToSubframe(Seconds(pktParams.V2XGenTime), m_slotDuration);
   double ElapsedTime;
   ElapsedTime = SubtractFrames(currentSF.frameNo+1, genTimeSF.frameNo, currentSF.subframeNo+1, genTimeSF.subframeNo)*m_slotDuration; //Expressed in ms
   double newPDB = pktParams.V2XPdb - ElapsedTime;
   // Same cap as V2XSelectResources: the sensing windows of this
   // implementation are bounded by m_maxPDB (110 ms).
   newPDB = std::min (newPDB, (double) (m_maxPDB - 1));
   NS_LOG_DEBUG("Elapsed time = " << ElapsedTime << " ms. PDB = " << pktParams.V2XPdb << " ms. New PDB = " << newPDB << " ms");

//  uint16_t totalLength = (uint32_t)( currentV2Xgrant.m_rbLenPscch + currentV2Xgrant.m_rbLenPssch); //Mode 4
   uint16_t L_SubCh = (uint32_t) currentV2Xgrant.m_grantTransmissions[currentV2Xgrant.m_TxIndex].m_rbLenPssch/m_nsubCHsize;
   uint16_t NSubCh = std::floor(m_BW_RBs / m_nsubCHsize);
   
   std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Sa, L1, Sa_noPastTx;
 
//   Sa = SelectionWindow (currentSF, (newPDB-1)/m_slotDuration, NSubCh - L_SubCh + 1);
   // The window below starts T1 = 2 slots ahead. A packet with less budget left has nowhere to go
   if (newPDB < 2 * m_slotDuration)
   {
     NS_LOG_DEBUG ("No time left before the PDB, skipping the re-evaluation");
     return;
   }
   Sa = SelectionWindow (currentSF, (uint32_t)((newPDB-m_slotDuration)/m_slotDuration +1), NSubCh - L_SubCh + 1);
   if (ComputeResidualCSRs(Sa) == 0)
   {
     NS_FATAL_ERROR("Selection window is empty");
   }
   // Print the list of CSRs (Sa)
  /* NS_LOG_DEBUG("Printing the initial list Sa of candidate resources");
     UnimorePrintCSR(Sa);*/

//   if (m_rnti == m_debugNode)
//     std::cin.get();

   uint32_t iterationsCounter = 0, nCSR;
   double psschThresh = m_rsrpThreshold;

   //bool pastTxError = false, SelWindowError = false;

 /*  NS_LOG_INFO("Checking the entire selection window");
   for (std::vector <uint16_t>::iterator ItIt = GrantsToCheck.begin(); ItIt != GrantsToCheck.end(); ItIt++)
   {
     uint16_t CSRindex = ((uint32_t) currentV2Xgrant.m_grantTransmissions[*ItIt].m_rbStartPssch) / m_nsubCHsize;
     SidelinkCommResourcePool::SubframeInfo checkSF;
     checkSF.frameNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_nextReservedFrame - 1;
     checkSF.subframeNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_nextReservedSubframe - 1;
     NS_LOG_INFO("Checking grant index " << *ItIt << ": CSR index = " << CSRindex << " at SF(" << checkSF.frameNo << "," << checkSF.subframeNo << ")"); 

     for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator L1it = Sa.begin(); L1it != Sa.end(); L1it++)
     {
       if (L1it->first == CSRindex)
       {
         std::list<SidelinkCommResourcePool::SubframeInfo>::iterator collisionIT = std::find(L1it->second.begin(), L1it->second.end(), checkSF);
         if (collisionIT != L1it->second.end())
           NS_LOG_DEBUG("Re-evaluation not triggered");
         else
         {
           NS_LOG_UNCOND("UE " << m_rnti << " triggered a re-evaluation for CSR " << L1it->first << " at SF(" << checkSF.frameNo << "," << checkSF.subframeNo << ")");
           SelWindowError = true;     
           GrantsToChange.push_back(*ItIt);   
//           std::cin.get();
//           IT->second.m_currentV2XGrant = V2XSelectResources (currentSF.frameNo+1, currentSF.subframeNo+1, newPDB+m_slotDuration, pktParams.V2XPrsvp, pktParams.V2XMessageType, pktParams.V2XTrafficType, currentV2Xgrant.m_Cresel, pktParams.V2XPacketSize, pktParams.V2XReservationSize, ReEVALUATION); 
         }
       }
     }
   }*/


//   if ( (!SelWindowError) && (!pastTxError) )
   if (true)
   {   
     NS_LOG_INFO("Checking the entire selection window without past transmissions and without reservations");
     L1 = Mode2Step1 (Sa, currentSF, currentV2Xgrant, newPDB, NSubCh, L_SubCh, &iterationsCounter, &psschThresh, &nCSR, m_UMHvariant);
     for (std::vector <uint16_t>::iterator ItIt = GrantsToCheck.begin(); ItIt != GrantsToCheck.end(); ItIt++)
     {
       uint16_t CSRindex = ((uint32_t) currentV2Xgrant.m_grantTransmissions[*ItIt].m_rbStartPssch) / m_nsubCHsize;
       SidelinkCommResourcePool::SubframeInfo checkSF;
       checkSF.frameNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_nextReservedFrame - 1;
       checkSF.subframeNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_nextReservedSubframe - 1;
       NS_LOG_INFO("Checking grant index " << *ItIt << ": CSR index = " << CSRindex << " at SF(" << checkSF.frameNo << "," << checkSF.subframeNo << ")"); 
     // Print the list of CSRs (L1)
       for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator L1it = L1.begin(); L1it != L1.end(); L1it++)
       {
     //  NS_LOG_DEBUG("CSR index " << L1it->first);
         if (L1it->first == CSRindex)
         {
           std::list<SidelinkCommResourcePool::SubframeInfo>::iterator collisionIT = std::find(L1it->second.begin(), L1it->second.end(), checkSF);
           if (collisionIT != L1it->second.end())
             NS_LOG_DEBUG("Re-evaluation not triggered");
           else
           {
             NS_LOG_UNCOND("UE " << m_rnti << " triggered a re-evaluation for CSR " << L1it->first << " at SF(" << checkSF.frameNo << "," << checkSF.subframeNo << ")");
             GrantsToChange.push_back(*ItIt);
       //      std::cin.get();
       //      IT->second.m_currentV2XGrant = V2XSelectResources (currentSF.frameNo+1, currentSF.subframeNo+1, newPDB+m_slotDuration, pktParams.V2XPrsvp, pktParams.V2XMessageType, pktParams.V2XTrafficType, currentV2Xgrant.m_Cresel, pktParams.V2XPacketSize, pktParams.V2XReservationSize, ReEVALUATION); 
           }
         }
       }
     }
   }


   for(std::vector <uint16_t>::iterator ItIt = GrantsToCheck.begin(); ItIt != GrantsToCheck.end(); ItIt++)
   {
     if(std::find(GrantsToChange.begin(), GrantsToChange.end(), (*ItIt)) != GrantsToChange.end())
     {
       NS_LOG_INFO("Grant index " << (*ItIt) << ": change it"); 
     }
     else
     {
       NS_LOG_INFO("Grant index " << (*ItIt) << ": don't change it"); 
       GrantsOK.push_back(*ItIt);
     }
   }

   if (GrantsToChange.size() != 0)
   {

     if (m_reEvaluation)
       IT->second.m_currentV2XGrant = V2XChangeResources(IT->second.m_currentV2XGrant, GrantsToChange, GrantsOK, currentSF.frameNo+1, currentSF.subframeNo+1, newPDB+m_slotDuration, pktParams.V2XPacketSize, pktParams.V2XReservationSize, ReEVALUATION);

     NS_LOG_INFO("Before re-evaluation");
     for (std::map<uint16_t, V2XSchedulingInfo>::iterator ITgrant = currentV2Xgrant.m_grantTransmissions.begin(); ITgrant != currentV2Xgrant.m_grantTransmissions.end(); ITgrant++)
     {
       if(std::find(GrantsToChange.begin(), GrantsToChange.end(), ITgrant->first) != GrantsToChange.end())
         NS_LOG_INFO("Grant index " << ITgrant->first << " at SF(" << ITgrant->second.m_nextReservedFrame << "," <<  ITgrant->second.m_nextReservedSubframe << "), CSR " << ((uint32_t) ITgrant->second.m_rbStartPssch) / m_nsubCHsize << ", reservation size " << ITgrant->second.m_rbLenPssch << " RBs: Changed!");
       else
         NS_LOG_INFO("Grant index " << ITgrant->first << " at SF(" << ITgrant->second.m_nextReservedFrame << "," <<  ITgrant->second.m_nextReservedSubframe << "), CSR " << ((uint32_t) ITgrant->second.m_rbStartPssch) / m_nsubCHsize << ", reservation size " << ITgrant->second.m_rbLenPssch << " RBs: Not Changed!");
     }

     NS_LOG_INFO("After re-evaluation");
     for (std::map<uint16_t, V2XSchedulingInfo>::iterator ITgrant = IT->second.m_currentV2XGrant.m_grantTransmissions.begin(); ITgrant != IT->second.m_currentV2XGrant.m_grantTransmissions.end(); ITgrant++)
     {
       NS_LOG_INFO("Grant index " << ITgrant->first << " at SF(" << ITgrant->second.m_nextReservedFrame << "," <<  ITgrant->second.m_nextReservedSubframe << "), CSR " << ((uint32_t) ITgrant->second.m_rbStartPssch) / m_nsubCHsize << ", reservation size " << ITgrant->second.m_rbLenPssch << " RBs");
     }
//     std::cin.get();
   }

//   if (changeSelectedResources)
   if (GrantsToChange.size() != 0) //If a re-evaluation has been triggered
     IT->second.m_V2X_grant_fresh = true;

   NS_LOG_INFO("Storing re-evaluation information"); 
   for (std::vector <uint16_t>::iterator ItIt = GrantsToCheck.begin(); ItIt != GrantsToCheck.end(); ItIt++)
   {
     UeReEvaluationInfo tmpStorage;
     tmpStorage.nodeId = m_rnti;
     tmpStorage.time = Simulator::Now ().GetSeconds ();
     tmpStorage.checkedTxIndex = (*ItIt);
     tmpStorage.ReEvalSF.frameNo = currentSF.frameNo;
     tmpStorage.ReEvalSF.subframeNo = currentSF.subframeNo;
     tmpStorage.LastReEvalSF.frameNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_ReEvaluationFrame;
     tmpStorage.LastReEvalSF.subframeNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_ReEvaluationSubframe;
     tmpStorage.CheckSF.frameNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_nextReservedFrame - 1;
     tmpStorage.CheckSF.subframeNo = currentV2Xgrant.m_grantTransmissions[*ItIt].m_nextReservedSubframe - 1;
     tmpStorage.CheckCSR = ((uint32_t) currentV2Xgrant.m_grantTransmissions[*ItIt].m_rbStartPssch) / m_nsubCHsize;
     tmpStorage.freshGrant = IT->second.m_V2X_grant_fresh;
     tmpStorage.packetID = pktParams.V2XPacketID;
     tmpStorage.priority = pktParams.V2XPPPP;

     if(std::find(GrantsToChange.begin(), GrantsToChange.end(), (*ItIt)) != GrantsToChange.end())
     {
       tmpStorage.reSelection = true;  
       tmpStorage.reSelectionType = 0; // re-evaluation  
     } 
     else
     {
       tmpStorage.reSelection = false;  
       tmpStorage.reSelectionType = 0; // re-evaluation  
     }
  
     NrV2XUeMac::ReEvaluationStats.push_back(tmpStorage);
   }

   FlushReEvaluationStats (false);

//  std::cin.get();
}



NrV2XUeMac::V2XSidelinkGrant 
NrV2XUeMac::V2XChangeResources (V2XSidelinkGrant OriginalGrant, std::vector<uint16_t> GrantsToChangeIndex, std::vector<uint16_t> OkGrantsIndex, uint32_t frameNo, uint32_t subframeNo, double pdb, uint16_t PacketSize, uint16_t ReservationSize, reselectionTrigger V2Xtrigger)
{
   V2XSidelinkGrant V2XGrant;

   NS_ASSERT_MSG(OkGrantsIndex.size() < OriginalGrant.m_TxNumber, "Number of OK grants must be smaller than the total number of grants");

   NS_ASSERT_MSG(pdb < m_maxPDB, "Current implementation allows only PDB values smaller than 110 ms");

   frameNo --;
   subframeNo --; 

   V2XGrant.m_mcs = m_slGrantMcs;
   V2XGrant.m_RRI = OriginalGrant.m_RRI;

   V2XGrant.m_Cresel = OriginalGrant.m_Cresel;

   V2XGrant.m_tbSize = 0; 

   V2XGrant.m_TxNumber = OriginalGrant.m_TxNumber; 

   SidelinkCommResourcePool::SubframeInfo currentSF;
   currentSF.frameNo = frameNo;
   currentSF.subframeNo = subframeNo;

   NS_LOG_INFO("Re-Evaluation Requested Now: SF(" <<  currentSF.frameNo << "," << currentSF.subframeNo <<  "), Time: " << Simulator::Now ().GetSeconds () << "s, estimated SF(" 
   << SimulatorTimeToSubframe (Simulator::Now (), m_slotDuration).frameNo << "," << SimulatorTimeToSubframe (Simulator::Now (), m_slotDuration).subframeNo << ")");

   /*for(std::vector <uint16_t>::iterator ItIt = GrantsToChangeIndex.begin(); ItIt != GrantsToChangeIndex.end(); ItIt++)
   {
   //  uint16_t CSRindex = ((uint32_t) currentV2Xgrant.m_grantTransmissions[(*ItIt)].m_rbStartPssch) / m_nsubCHsize;
     NS_LOG_INFO("Change grant index: " << (*ItIt));
     NS_LOG_INFO("---- SF(" << OriginalGrant.m_grantTransmissions[(*ItIt)].m_nextReservedFrame << "," << OriginalGrant.m_grantTransmissions[(*ItIt)].m_nextReservedSubframe << "), CSR " << ((uint32_t) OriginalGrant.m_grantTransmissions[(*ItIt)].m_rbStartPssch) / m_nsubCHsize);
   }

   for(std::vector <uint16_t>::iterator ItIt = OkGrantsIndex.begin(); ItIt != OkGrantsIndex.end(); ItIt++)
   {
   //  uint16_t CSRindex = ((uint32_t) currentV2Xgrant.m_grantTransmissions[(*ItIt)].m_rbStartPssch) / m_nsubCHsize;
     NS_LOG_INFO("Don't change grant index: " << (*ItIt));
     NS_LOG_INFO("---- SF(" << OriginalGrant.m_grantTransmissions[(*ItIt)].m_nextReservedFrame << "," << OriginalGrant.m_grantTransmissions[(*ItIt)].m_nextReservedSubframe << "), CSR " << ((uint32_t) OriginalGrant.m_grantTransmissions[(*ItIt)].m_rbStartPssch) / m_nsubCHsize);
   }*/

   uint16_t nsubCHsize = m_nsubCHsize; // [RB]
   uint16_t NSubCh; //the total number of subchannels
   NSubCh = std::floor(m_BW_RBs / nsubCHsize); // 50/10 
   uint16_t L_SubCh = m_L_SubCh, L_RBs; // the number of subchannels for the reservation
    	 
   uint32_t AdjustedPacketSize, AdjustedReservationSize;  
   AdjustedPacketSize = m_NRamc->GetSlSubchAndTbSizeFromMcs (PacketSize, V2XGrant.m_mcs , m_nsubCHsize, m_BW_RBs, &L_SubCh, &L_RBs) / 8;
   L_SubCh/= m_nsubCHsize;
   NS_LOG_DEBUG("Reserving resources for packet size: " << PacketSize << " B, adjusted to " << AdjustedPacketSize << " B, required RBs = " << L_RBs << ", required subchannels " << L_SubCh);

   AdjustedReservationSize = m_NRamc->GetSlSubchAndTbSizeFromMcs (ReservationSize, V2XGrant.m_mcs , m_nsubCHsize, m_BW_RBs, &L_SubCh, &L_RBs) / 8;
   L_SubCh/= m_nsubCHsize;
   L_SubCh = OriginalGrant.m_grantTransmissions[1].m_rbLenPssch/m_nsubCHsize; //TODO Comment if you want the reservation size to change 
   NS_LOG_DEBUG("Actual reservation size is: " << ReservationSize << " B, adjusted to " << AdjustedReservationSize << " B, required RBs = " << L_RBs << ", required subchannels " << L_SubCh);

//   uint16_t N_CSR_per_SF = NSubCh - L_SubCh + 1;
   NS_LOG_INFO("N_CSR_per_SF: " << (int) NSubCh - L_SubCh + 1);
   double T_2 = pdb - m_slotDuration; 
   uint32_t T_2_slots = T_2/m_slotDuration;

   uint16_t nbRb_Pssch = L_SubCh*nsubCHsize ; //FIXME: Mode 2 PSSCH
   uint16_t nbRb_Pscch = nsubCHsize ; //FIXME: Mode 2 PSCCH (Occupy only the first subchannel)

   Ptr<UniformRandomVariable> uniformRnd = CreateObject<UniformRandomVariable> ();
                      
   // Second Option to build the list
   std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> > Sa, L1;
   std::vector<CandidateCSRl2> finalL2; 
   uint32_t iterationsCounter = 0;
   double psschThresh = m_rsrpThreshold;

   Sa = SelectionWindow (currentSF, T_2_slots, NSubCh - L_SubCh + 1);

   NS_LOG_DEBUG("Initial list Sa size: " << ComputeResidualCSRs (Sa) );

   uint32_t nCSRinitial = ComputeResidualCSRs (Sa);
   uint32_t nCSRpastTx, nCSRfinal;

   // Print the list of CSRs (Sa)
  /* NS_LOG_DEBUG("Printing the initial list Sa of candidate resources");
     UnimorePrintCSR(Sa);*/

//   if (m_rnti == m_debugNode)
//     std::cin.get();

   L1 = Mode2Step1 (Sa, currentSF, V2XGrant, T_2, NSubCh, L_SubCh, &iterationsCounter, &psschThresh, &nCSRpastTx, false);

   nCSRfinal = ComputeResidualCSRs (L1);

   NS_LOG_INFO("Initial list size = " << nCSRinitial << ". After removing past Tx = " << nCSRpastTx << ". After removing reservations = " << nCSRfinal);

   std::vector<CandidateCSRl2> L2EquivalentVector;
   CandidateCSRl2 FinalL2tmpItem;
   for(std::map<uint16_t,std::list<SidelinkCommResourcePool::SubframeInfo> >::iterator L1it = L1.begin(); L1it != L1.end(); L1it++)
   {
     //  NS_LOG_DEBUG("CSR index " << L1it->first);
     for(std::list<SidelinkCommResourcePool::SubframeInfo>::iterator FrameIT = L1it->second.begin(); FrameIT != L1it->second.end(); FrameIT++)
     {
       FinalL2tmpItem.CSRIndex = L1it->first;
       FinalL2tmpItem.subframe = (*FrameIT);
       FinalL2tmpItem.rssi = 0;
       finalL2.push_back (FinalL2tmpItem);
     }
     //   NS_LOG_DEBUG("Frame " << FrameIT->frameNo << " subframe " << FrameIT->subframeNo);
   }

   uint16_t firstSelectedCSR;
   SidelinkCommResourcePool::SubframeInfo firstSelectedSF;

   uint16_t secondSelectedCSR;
   SidelinkCommResourcePool::SubframeInfo secondSelectedSF;

   if (OriginalGrant.m_TxNumber > 2)
   {
     // Three transmissions: replace the ones to change by candidates within 32 slots of the
     // transmissions that stay, on slots no other transmission of the TB uses
     V2XGrant.m_TxIndex = OriginalGrant.m_TxIndex;
     V2XGrant.m_grantTransmissions = OriginalGrant.m_grantTransmissions;
     std::vector<SidelinkCommResourcePool::SubframeInfo> used;
     for (std::map<uint16_t, V2XSchedulingInfo>::iterator t = V2XGrant.m_grantTransmissions.begin (); t != V2XGrant.m_grantTransmissions.end (); ++t)
     {
       SidelinkCommResourcePool::SubframeInfo sf;
       sf.frameNo = t->second.m_nextReservedFrame - 1;
       sf.subframeNo = t->second.m_nextReservedSubframe - 1;
       used.push_back (sf);
     }
     Ptr<UniformRandomVariable> pick = CreateObject<UniformRandomVariable> ();
     for (std::vector<uint16_t>::iterator index = GrantsToChangeIndex.begin (); index != GrantsToChangeIndex.end (); ++index)
     {
       std::vector<CandidateCSRl2> candidates, anywhere;
       for (std::vector<CandidateCSRl2>::iterator c = finalL2.begin (); c != finalL2.end (); ++c)
       {
         if (std::find (used.begin (), used.end (), c->subframe) != used.end ())
           continue;
         anywhere.push_back (*c);
         bool inWindow = true; // within 32 slots of every other transmission of the TB
         for (std::map<uint16_t, V2XSchedulingInfo>::iterator other = V2XGrant.m_grantTransmissions.begin (); other != V2XGrant.m_grantTransmissions.end () && inWindow; ++other)
         {
           if (other->first == *index)
             continue;
           SidelinkCommResourcePool::SubframeInfo sf;
           sf.frameNo = other->second.m_nextReservedFrame - 1;
           sf.subframeNo = other->second.m_nextReservedSubframe - 1;
           inWindow = EvaluateSlotsDifference (sf, c->subframe, m_maxPDB/m_slotDuration) < 32;
         }
         if (inWindow)
           candidates.push_back (*c);
       }
       if (candidates.empty ())
         candidates = anywhere;
       if (candidates.empty ())
       {
         NS_LOG_INFO ("No free slot to move transmission " << *index << ", it keeps its resource");
         continue;
       }
       CandidateCSRl2 chosen = candidates[pick->GetInteger (0, candidates.size () - 1)];
       V2XSchedulingInfo &t = V2XGrant.m_grantTransmissions[*index];
       t.m_rbLenPssch = nbRb_Pssch;
       t.m_rbLenPscch = nbRb_Pscch;
       t.m_nextReservedFrame = chosen.subframe.frameNo + 1;
       t.m_nextReservedSubframe = chosen.subframe.subframeNo + 1;
       t.m_rbStartPscch = chosen.CSRIndex * nsubCHsize;
       t.m_rbStartPssch = chosen.CSRIndex * nsubCHsize;
       SidelinkCommResourcePool::SubframeInfo reEvaluation = ComputeReEvaluationFrame (t.m_nextReservedFrame, t.m_nextReservedSubframe);
       t.m_ReEvaluationFrame = reEvaluation.frameNo;
       t.m_ReEvaluationSubframe = reEvaluation.subframeNo;
       t.m_SelectionTrigger = V2Xtrigger;
       t.m_announced = false;
       t.m_EnableReEvaluation = true;
       used.push_back (chosen.subframe);
     }
     // The transmissions still to come, in time order from the current index
     std::vector<V2XSchedulingInfo> coming;
     for (std::map<uint16_t, V2XSchedulingInfo>::iterator t = V2XGrant.m_grantTransmissions.begin (); t != V2XGrant.m_grantTransmissions.end (); ++t)
     {
       if (t->first >= V2XGrant.m_TxIndex)
         coming.push_back (t->second);
     }
     std::sort (coming.begin (), coming.end (), [&currentSF] (const V2XSchedulingInfo &a, const V2XSchedulingInfo &b)
                { return SubtractFrames (a.m_nextReservedFrame - 1, currentSF.frameNo, a.m_nextReservedSubframe - 1, currentSF.subframeNo)
                         < SubtractFrames (b.m_nextReservedFrame - 1, currentSF.frameNo, b.m_nextReservedSubframe - 1, currentSF.subframeNo); });
     for (std::size_t k = 0; k < coming.size (); ++k)
     {
       V2XGrant.m_grantTransmissions[V2XGrant.m_TxIndex + k] = coming[k];
     }
     SetAnnouncements (V2XGrant.m_grantTransmissions, V2XGrant.m_TxIndex);
   }
   else if (GrantsToChangeIndex.size() == OriginalGrant.m_TxNumber)
   {
     NS_LOG_INFO("UE " << m_rnti << " scheduled " << V2XGrant.m_TxNumber << " tranmissions: change all the resource(s)");

   //  V2XGrant.m_TxIndex = 1;
     V2XGrant.m_TxIndex = OriginalGrant.m_TxIndex;

     Ptr<UniformRandomVariable> selectFromL2 = CreateObject<UniformRandomVariable> ();
     CandidateCSRl2 FirstSelectedResource = finalL2[selectFromL2 -> GetInteger (0, finalL2.size () - 1)];

     firstSelectedCSR = FirstSelectedResource.CSRIndex;
     firstSelectedSF = FirstSelectedResource.subframe;
     NS_LOG_DEBUG("Now: UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Selected CSR index " << firstSelectedCSR << " at SF(" << firstSelectedSF.frameNo << "," << firstSelectedSF.subframeNo << "). Adjusted to SF(" << firstSelectedSF.frameNo+1 << "," << firstSelectedSF.subframeNo+1 << ")");

     V2XSchedulingInfo firstSelection, secondSelection;
     firstSelection.m_rbLenPssch = nbRb_Pssch;
     firstSelection.m_rbLenPscch = nbRb_Pscch;
     firstSelection.m_nextReservedSubframe = firstSelectedSF.subframeNo+1;
     firstSelection.m_nextReservedFrame = firstSelectedSF.frameNo+1;
     firstSelection.m_rbStartPscch = firstSelectedCSR * nsubCHsize; // (Mode 2)
     firstSelection.m_rbStartPssch = firstSelectedCSR * nsubCHsize; // (Mode 2)

     SidelinkCommResourcePool::SubframeInfo firstReEvaluationSF = ComputeReEvaluationFrame(firstSelection.m_nextReservedFrame, firstSelection.m_nextReservedSubframe);
     firstSelection.m_ReEvaluationFrame = firstReEvaluationSF.frameNo;
     firstSelection.m_ReEvaluationSubframe = firstReEvaluationSF.subframeNo;
     firstSelection.m_EnableReEvaluation = true;
     firstSelection.m_SelectionTrigger = V2Xtrigger;
     firstSelection.m_announced = false;

     if (V2XGrant.m_TxNumber > 1) // if there is more than one scheduled Txion
     {
       NS_LOG_DEBUG ("Re-transmissions enabled! Selecting another SSR");
      /* for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
       {
         NS_LOG_DEBUG("CSRindex: " << (int) L2It->CSRIndex << ", SF(" <<  L2It->subframe.frameNo << "," << L2It->subframe.subframeNo << "), RSSI: " <<  L2It->rssi << " mW");
       }
       std::cin.get();*/
       std::vector<CandidateCSRl2> CandidateList_ReTx; 
       for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
       {
         if (!(L2It->subframe == FirstSelectedResource.subframe) && EvaluateSlotsDifference(firstSelectedSF, L2It->subframe, m_maxPDB/m_slotDuration) < 32)
            CandidateList_ReTx.push_back(*L2It);
       }

  /*     NS_LOG_DEBUG("Print the new list of candidate resources");
       for (std::vector<CandidateCSRl2>::iterator L2It = CandidateList_ReTx.begin (); L2It != CandidateList_ReTx.end (); L2It++)
       {
         NS_LOG_DEBUG("CSRindex: " << (int) L2It->CSRIndex << ", SF(" <<  L2It->subframe.frameNo << "," << L2It->subframe.subframeNo << "), RSSI: " <<  L2It->rssi << " mW");
       }
       std::cin.get();*/

       bool enableSecondReEvaluation;
       if (CandidateList_ReTx.size() == 0)
       { 
         NS_LOG_INFO("There are not enough resources within the 32 slots, building a new list");
         enableSecondReEvaluation =  true;
         CandidateList_ReTx.clear();
         for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
         {
           if (!(L2It->subframe == FirstSelectedResource.subframe))
              CandidateList_ReTx.push_back(*L2It);
         }
       }
       else
       {
         enableSecondReEvaluation = false;
       }

 //      NS_ASSERT_MSG(CandidateList_ReTx.size() != 0, "Candidate resources list for re-transmissions is empty");
       if (CandidateList_ReTx.size() != 0) 
       { 
         NS_LOG_INFO("There are enough resources for a new selection");
         CandidateCSRl2 SecondSelectedResource = CandidateList_ReTx[selectFromL2 -> GetInteger (0, CandidateList_ReTx.size () - 1)];
         secondSelectedCSR = SecondSelectedResource.CSRIndex;
         secondSelectedSF = SecondSelectedResource.subframe;

         NS_LOG_DEBUG("Now: UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Selected CSR index " << secondSelectedCSR << " at SF(" << secondSelectedSF.frameNo << "," << secondSelectedSF.subframeNo << "). Adjusted to SF(" << secondSelectedSF.frameNo+1 << "," << secondSelectedSF.subframeNo+1 << ")");

         NS_ASSERT_MSG(!(firstSelectedSF.frameNo == secondSelectedSF.frameNo && firstSelectedSF.subframeNo == secondSelectedSF.subframeNo ), "First and second selection should be on different slots");  

         secondSelection.m_rbLenPssch = nbRb_Pssch;
         secondSelection.m_rbLenPscch = nbRb_Pscch;
         secondSelection.m_nextReservedSubframe = secondSelectedSF.subframeNo+1;
         secondSelection.m_nextReservedFrame = secondSelectedSF.frameNo+1;
         secondSelection.m_rbStartPscch = secondSelectedCSR * nsubCHsize; // (Mode 2)
         secondSelection.m_rbStartPssch = secondSelectedCSR * nsubCHsize; // (Mode 2)
    
         SidelinkCommResourcePool::SubframeInfo secondReEvaluationSF = ComputeReEvaluationFrame(secondSelection.m_nextReservedFrame, secondSelection.m_nextReservedSubframe);
         secondSelection.m_ReEvaluationFrame = secondReEvaluationSF.frameNo;
         secondSelection.m_ReEvaluationSubframe = secondReEvaluationSF.subframeNo;
         secondSelection.m_EnableReEvaluation = true;
         secondSelection.m_SelectionTrigger = V2Xtrigger;
         secondSelection.m_announced = false;

         NS_LOG_INFO("Slots difference = " << EvaluateSlotsDifference(firstSelectedSF, secondSelectedSF, m_maxPDB/m_slotDuration));
        
         V2XGrant.m_grantTransmissions = UnimoreSortSelections(firstSelection, secondSelection, m_maxPDB/m_slotDuration); //Sort the two grants

         if (!enableSecondReEvaluation)
           V2XGrant.m_grantTransmissions[2].m_EnableReEvaluation = false;
       }
       else
       {
         NS_LOG_INFO("There are not enough resources, keep the original grant");
         V2XGrant.m_grantTransmissions = OriginalGrant.m_grantTransmissions;
       }
     }
     else
     {
       V2XGrant.m_grantTransmissions.insert(std::pair<uint16_t, V2XSchedulingInfo> (1, firstSelection));
     }

   }
   else if ((OriginalGrant.m_TxNumber > 1) && (OriginalGrant.m_TxIndex == OriginalGrant.m_TxNumber)) //Re-evaluate only the re-transmission
   {
     NS_ASSERT_MSG((GrantsToChangeIndex.size() == 1) && (GrantsToChangeIndex[0] == OriginalGrant.m_TxNumber), "Something wrong with the re-evaluation of second transmission");

     V2XGrant.m_TxIndex = OriginalGrant.m_TxIndex;

     NS_LOG_INFO("UE " << m_rnti << " scheduled " << V2XGrant.m_TxNumber << " tranmissions: change only the second transmission at index " << V2XGrant.m_TxIndex);

     Ptr<UniformRandomVariable> selectFromL2 = CreateObject<UniformRandomVariable> ();
     CandidateCSRl2 SecondSelectedResource = finalL2[selectFromL2 -> GetInteger (0, finalL2.size () - 1)];

     secondSelectedCSR = SecondSelectedResource.CSRIndex;
     secondSelectedSF = SecondSelectedResource.subframe;

     NS_LOG_DEBUG("Now: UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Selected CSR index " << secondSelectedCSR << " at SF(" << secondSelectedSF.frameNo << "," << secondSelectedSF.subframeNo << "). Adjusted to SF(" << secondSelectedSF.frameNo+1 << "," << secondSelectedSF.subframeNo+1 << ")");

     V2XSchedulingInfo firstSelection, secondSelection;
     secondSelection.m_rbLenPssch = nbRb_Pssch;
     secondSelection.m_rbLenPscch = nbRb_Pscch;
     secondSelection.m_nextReservedSubframe = secondSelectedSF.subframeNo+1;
     secondSelection.m_nextReservedFrame = secondSelectedSF.frameNo+1;
     secondSelection.m_rbStartPscch = secondSelectedCSR * nsubCHsize; // (Mode 2)
     secondSelection.m_rbStartPssch = secondSelectedCSR * nsubCHsize; // (Mode 2)
    
     SidelinkCommResourcePool::SubframeInfo secondReEvaluationSF = ComputeReEvaluationFrame(secondSelection.m_nextReservedFrame, secondSelection.m_nextReservedSubframe);
     secondSelection.m_ReEvaluationFrame = secondReEvaluationSF.frameNo;
     secondSelection.m_ReEvaluationSubframe = secondReEvaluationSF.subframeNo;
     secondSelection.m_EnableReEvaluation = true;
     secondSelection.m_SelectionTrigger = V2Xtrigger;
     secondSelection.m_announced = false;

     V2XGrant.m_grantTransmissions = OriginalGrant.m_grantTransmissions;
  
     firstSelection = V2XGrant.m_grantTransmissions[1];
     firstSelectedSF.frameNo = firstSelection.m_nextReservedFrame-1;
     firstSelectedSF.subframeNo = firstSelection.m_nextReservedSubframe-1;

     if (EvaluateSlotsDifference(firstSelectedSF, secondSelectedSF, m_maxPDB/m_slotDuration) < 32)
       secondSelection.m_EnableReEvaluation = false;

     V2XGrant.m_grantTransmissions[2] = secondSelection;
 //    NS_LOG_UNCOND("Cambio solo la ri-trasmissione");
 //    std::cin.get();
   }
   else if ((OriginalGrant.m_TxNumber > 1) && (OriginalGrant.m_TxIndex < OriginalGrant.m_TxNumber) && (GrantsToChangeIndex.size() < OriginalGrant.m_TxNumber))
   {
     NS_LOG_INFO("Change only a portion of the resources");
     NS_LOG_INFO("UE " << m_rnti << " scheduled " << V2XGrant.m_TxNumber << " tranmissions");

     V2XGrant.m_TxIndex = OriginalGrant.m_TxIndex;

     V2XSchedulingInfo firstSelection, secondSelection;
     firstSelection.m_rbLenPssch = nbRb_Pssch;
     firstSelection.m_rbLenPscch = nbRb_Pscch;
     firstSelection.m_nextReservedSubframe = OriginalGrant.m_grantTransmissions[OkGrantsIndex[0]].m_nextReservedSubframe;
     firstSelection.m_nextReservedFrame = OriginalGrant.m_grantTransmissions[OkGrantsIndex[0]].m_nextReservedFrame;
     firstSelection.m_rbStartPscch = OriginalGrant.m_grantTransmissions[OkGrantsIndex[0]].m_rbStartPscch; // (Mode 2)
     firstSelection.m_rbStartPssch = OriginalGrant.m_grantTransmissions[OkGrantsIndex[0]].m_rbStartPssch; // (Mode 2)

     SidelinkCommResourcePool::SubframeInfo firstReEvaluationSF = ComputeReEvaluationFrame(firstSelection.m_nextReservedFrame, firstSelection.m_nextReservedSubframe);
     firstSelection.m_ReEvaluationFrame = firstReEvaluationSF.frameNo;
     firstSelection.m_ReEvaluationSubframe = firstReEvaluationSF.subframeNo;
     firstSelection.m_EnableReEvaluation = true;
     firstSelection.m_SelectionTrigger = OriginalGrant.m_grantTransmissions[OkGrantsIndex[0]].m_SelectionTrigger;
     firstSelection.m_announced = OriginalGrant.m_grantTransmissions[OkGrantsIndex[0]].m_announced;

     firstSelectedCSR = ((uint32_t)firstSelection.m_rbStartPssch) / m_nsubCHsize;
     firstSelectedSF.frameNo = firstSelection.m_nextReservedFrame-1;
     firstSelectedSF.subframeNo = firstSelection.m_nextReservedSubframe-1;

     NS_LOG_DEBUG("Now: UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Selected CSR index " << firstSelectedCSR << " at SF(" << firstSelectedSF.frameNo << "," << firstSelectedSF.subframeNo << "). Adjusted to SF(" << firstSelectedSF.frameNo+1 << "," << firstSelectedSF.subframeNo+1 << ")");

     std::vector<CandidateCSRl2> CandidateList_ReTx; 
     for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
     {
       if (!(L2It->subframe == firstSelectedSF) && EvaluateSlotsDifference(firstSelectedSF, L2It->subframe, m_maxPDB/m_slotDuration) < 32)
          CandidateList_ReTx.push_back(*L2It);
     }

//     NS_ASSERT_MSG(CandidateList_ReTx.size() != 0, "Candidate resources list for re-transmissions is empty");

     bool enableSecondReEvaluation;
     if (CandidateList_ReTx.size() == 0)
     { 
       NS_LOG_INFO("There are not enough resources within the 32 slots, building a new list");
       enableSecondReEvaluation =  true;
       CandidateList_ReTx.clear();
       for (std::vector<CandidateCSRl2>::iterator L2It = finalL2.begin (); L2It != finalL2.end (); L2It++)
       {
         if (!(L2It->subframe == firstSelectedSF))
            CandidateList_ReTx.push_back(*L2It);
       }
     }
     else
     {
       enableSecondReEvaluation = false;
     }

     if (CandidateList_ReTx.size() != 0) 
     { 
       NS_LOG_INFO("There are enough resources for a new selection");
       Ptr<UniformRandomVariable> selectFromL2 = CreateObject<UniformRandomVariable> ();
       CandidateCSRl2 SecondSelectedResource = CandidateList_ReTx[selectFromL2 -> GetInteger (0, CandidateList_ReTx.size () - 1)];
       secondSelectedCSR = SecondSelectedResource.CSRIndex;
       secondSelectedSF = SecondSelectedResource.subframe;

       NS_LOG_DEBUG("Now: UE " << m_rnti << " at SF(" << currentSF.frameNo << "," << currentSF.subframeNo << ") Selected CSR index " << secondSelectedCSR << " at SF(" << secondSelectedSF.frameNo << "," << secondSelectedSF.subframeNo << "). Adjusted to SF(" << secondSelectedSF.frameNo+1 << "," << secondSelectedSF.subframeNo+1 << ")");

       NS_ASSERT_MSG(!(firstSelectedSF.frameNo == secondSelectedSF.frameNo && firstSelectedSF.subframeNo == secondSelectedSF.subframeNo ), "First and second selection should be on different slots");  

       secondSelection.m_rbLenPssch = nbRb_Pssch;
       secondSelection.m_rbLenPscch = nbRb_Pscch;
       secondSelection.m_nextReservedSubframe = secondSelectedSF.subframeNo+1;
       secondSelection.m_nextReservedFrame = secondSelectedSF.frameNo+1;
       secondSelection.m_rbStartPscch = secondSelectedCSR * nsubCHsize; // (Mode 2)
       secondSelection.m_rbStartPssch = secondSelectedCSR * nsubCHsize; // (Mode 2)
    
       SidelinkCommResourcePool::SubframeInfo secondReEvaluationSF = ComputeReEvaluationFrame(secondSelection.m_nextReservedFrame, secondSelection.m_nextReservedSubframe);
       secondSelection.m_ReEvaluationFrame = secondReEvaluationSF.frameNo;
       secondSelection.m_ReEvaluationSubframe = secondReEvaluationSF.subframeNo;
       secondSelection.m_EnableReEvaluation = true;
       secondSelection.m_SelectionTrigger = V2Xtrigger;
       secondSelection.m_announced = false;

       NS_LOG_INFO("Slots difference = " << EvaluateSlotsDifference(firstSelectedSF, secondSelectedSF, m_maxPDB/m_slotDuration));
        
       V2XGrant.m_grantTransmissions = UnimoreSortSelections(firstSelection, secondSelection, m_maxPDB/m_slotDuration); //Sort the two grants

       if (!enableSecondReEvaluation)
         V2XGrant.m_grantTransmissions[2].m_EnableReEvaluation = false;
     }
     else
     {
       NS_LOG_INFO("There are not enough resources, keep the original grant");
       V2XGrant.m_grantTransmissions = OriginalGrant.m_grantTransmissions;
     }

   }
   else
   {
     NS_FATAL_ERROR("NrV2XUeMac::V2XChangeResources -> Unhandled option in the re-evaluation of resources");
   }


   UeSelectionInfo tmp;
   tmp.selGrant = V2XGrant;
   tmp.RSRPthresh = psschThresh-3;
   tmp.iterations = iterationsCounter;
   tmp.time = Simulator::Now ().GetSeconds();
   tmp.selFrame.frameNo = currentSF.frameNo;
   tmp.selFrame.subframeNo = currentSF.subframeNo;
   tmp.nodeId = m_rnti;
   tmp.nCSRfinal = nCSRfinal;
   tmp.nCSRpastTx = nCSRpastTx;
   tmp.nCSRinitial = nCSRinitial;
   tmp.pdb = pdb;

   tmp.priority = m_txPriority;
   NrV2XUeMac::SelectedGrants.push_back(tmp);

   return V2XGrant;
}



std::list< Ptr<SidelinkRxDiscResourcePool> > 
NrV2XUeMac::GetDiscRxPools ()
{
  NS_LOG_FUNCTION (this);
  return m_discRxPools;
}

Ptr<SidelinkTxDiscResourcePool>
NrV2XUeMac::GetDiscTxPool ()
{
  NS_LOG_FUNCTION (this);
  return m_discTxPools.m_pool; 
}



// ---------------------------------------------------------------------------------------
// Repeated Contention Scheduling (RCS), A. Rolich et al., MAIN 2026, arXiv:2607.06103
//
// Frames of RcsFrame ms; the first RcsContentionTime ms hold the contention and carry no
// data, the other slots carry K = (slots - contention slots) x sub-channels per slot SCs,
// numbered slot by slot. A new packet joins the contention of the first frame that starts
// at or after its arrival. After that contention time the UE reads its result: a winner
// of SC j sends the packet once on SC j of that frame; a loser joins the next frame if the
// first data slot of the next frame is still within the PDB, otherwise the packet is
// dropped. No sensing, no reservation, no re-evaluation.

void
NrV2XUeMac::RcsRegisterFlow (Ptr<NrV2XRcsContention> contention, std::map <uint32_t, PoolInfo>::iterator poolIt,
                             uint64_t frameIndex)
{
  PoolInfo::RcsFlowState &state = poolIt->second.m_rcsState;
  contention->Register (frameIndex, m_rnti, m_rcsMobility, state.priority, state.neededScs);
  state.frameIndex = frameIndex;
  state.contentions++;
  state.contended = true;
  state.waiting = false;
  state.contendedScs = state.neededScs;
  m_rcsHeld = true;
  m_rcsHeldFrame = frameIndex;
  m_rcsHeldDst = poolIt->first;
}

void
NrV2XUeMac::RcsSchedule (std::map <uint32_t, PoolInfo>::iterator poolIt,
                         std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::iterator itBsr,
                         uint32_t frameNo, uint32_t subframeNo)
{
  PoolInfo::RcsFlowState &state = poolIt->second.m_rcsState;
  uint32_t frameSlots = (uint32_t) std::lround (m_rcsFrame / m_slotDuration);
  uint32_t contentionSlots = (uint32_t) std::lround (m_rcsContentionTime / m_slotDuration);
  uint32_t scPerSlot = m_BW_RBs / m_nsubCHsize;
  uint64_t now = (uint64_t) std::llround (Simulator::Now ().GetSeconds () * 1000.0 / m_slotDuration);

  if (itBsr == m_slBsrReceived.end () || itBsr->second.txQueueSize == 0)
    {
      if (state.contended && m_rcsHeld && m_rcsHeldDst == poolIt->first && now < m_rcsHeldFrame * frameSlots)
        {
          NrV2XRcsContention::Get ()->Unregister (m_rcsHeldFrame, m_rnti);
          m_rcsHeld = false;
          state = PoolInfo::RcsFlowState ();
        }
      return;
    }
  if (itBsr->second.alreadyUESelected || poolIt->second.m_V2X_grant_received)
    {
      return;  // a won SC is already scheduled on this flow
    }

  Ptr<NrV2XRcsContention> contention = NrV2XRcsContention::Get ();
  if (m_rcsMobility == 0)
    {
      NodeContainer nodes = NodeContainer::GetGlobal ();
      for (NodeContainer::Iterator n = nodes.Begin (); n != nodes.End (); ++n)
        {
          if ((*n)->GetId () == m_rnti)
            {
              m_rcsMobility = (*n)->GetObject<MobilityModel> ();
              break;
            }
        }
      NS_ABORT_MSG_IF (m_rcsMobility == 0, "RCS: no mobility model for node " << m_rnti);
    }

  NS_ABORT_MSG_IF (frameSlots <= contentionSlots || scPerSlot == 0
                   || (frameSlots - contentionSlots) * scPerSlot != contention->GetScPerFrame (),
                   "RCS: " << frameSlots - contentionSlots << " data slots x " << scPerSlot
                   << " sub-channels differ from ScPerFrame " << contention->GetScPerFrame ());
  if (contention->GetScPerSlot () == 0)
    {
      contention->SetScPerSlot (scPerSlot);
    }
  NS_ABORT_MSG_IF (contention->GetScPerSlot () != scPerSlot,
                   "RCS: ScPerSlot " << contention->GetScPerSlot () << " differs from MAC scPerSlot " << scPerSlot);

  int64_t packetId = itBsr->second.V2XPacketID;
  double genMs = itBsr->second.V2XGenTime * 1000.0;
  double pdb = itBsr->second.V2XPdb;

  // 1. If RLC replaced a queued SDU before this frame's contention started, release the old
  // registration so the replacement packet checks oversize, neededScs, and PDB cleanly.
  if (state.contended && packetId != state.packetId && now < state.frameIndex * frameSlots)
    {
      contention->Unregister (state.frameIndex, m_rnti);
      state.contended = false;
      state.contentions = 0;
      m_rcsHeld = false;
    }

  // If contention is still running or already ended, collect its result at dataStart
  bool haveResult = false;
  int32_t wonSc = -1;
  uint64_t resolvedFrame = state.frameIndex;
  uint16_t contendedScs = state.contendedScs;
  uint32_t resolvedContentions = state.contentions;
  if (state.contended)
    {
      uint64_t dataStart = state.frameIndex * frameSlots + contentionSlots;
      if (now < dataStart)
        {
          return;  // contention is not over yet
        }
      wonSc = contention->GetResult (state.frameIndex, m_rnti);
      haveResult = true;
      state.contended = false;
      m_rcsHeld = false;
    }

  // 2. Initialize or update tracking when RLC presents a new SDU
  if (packetId != state.packetId)
    {
      uint32_t pduBytes = itBsr->second.txQueueSize + RLC_UM_HEADER_BYTES;
      if (m_NRamc->GetSlMaxTbSize (m_slGrantMcs, m_nsubCHsize, m_BW_RBs) < pduBytes)
        {
          DiscardQueuedPacket (itBsr, "oversize");
          state = PoolInfo::RcsFlowState ();
          return;
        }
      uint16_t TBlen_subCH = 0, TBlen_RBs = 0;
      m_NRamc->GetSlSubchAndTbSizeFromMcs (pduBytes, m_slGrantMcs, m_nsubCHsize, m_BW_RBs, &TBlen_subCH, &TBlen_RBs);
      uint16_t neededScs = TBlen_subCH / m_nsubCHsize;
      NS_ABORT_MSG_IF (neededScs == 0 || neededScs > scPerSlot,
                       "RCS: packet (" << itBsr->second.txQueueSize << " B + " << RLC_UM_HEADER_BYTES
                       << " B RLC) needs " << neededScs << " SCs per slot (> " << scPerSlot << ")");
      NS_ABORT_MSG_IF (neededScs > contention->GetScPerGroup (),
                       "RCS: packet (" << itBsr->second.txQueueSize << " B + " << RLC_UM_HEADER_BYTES
                       << " B RLC) needs " << neededScs << " sub-channels per slot, but J = "
                       << contention->GetGroups () << " leaves only w = " << contention->GetScPerGroup ()
                       << " SCs per group");

      state.packetId = packetId;
      state.genMs = genMs;
      state.pdb = pdb;
      state.neededScs = neededScs;
      state.priority = itBsr->second.V2XPPPP;
      if (!haveResult)
        {
          state.contentions = 0;
          state.waiting = true;
          state.frameIndex = (now + frameSlots - 1) / frameSlots;
        }
    }

  // 3. Process any resolved contention result
  if (haveResult)
    {
      uint64_t dataStart = resolvedFrame * frameSlots + contentionSlots;
      if (wonSc >= 0)
        {
          if (state.neededScs > contendedScs)
            {
              // A larger packet replaced the previous SDU mid-contention: re-contend for neededScs next frame
              uint64_t next = resolvedFrame + 1;
              double nextDelay = (next * frameSlots + contentionSlots) * m_slotDuration - state.genMs;
              if (nextDelay > state.pdb)
                {
                  RcsLog (state.packetId, state.genMs, resolvedFrame, resolvedContentions,
                          2, -1, nextDelay, -1, state.priority, state.neededScs);
                  RcsDrop (poolIt, itBsr, 2, "rcs-pdb-expired");
                  return;
                }
              RcsLog (state.packetId, state.genMs, resolvedFrame, resolvedContentions,
                      1, -1, nextDelay, -1, state.priority, state.neededScs);
              state.waiting = true;
              state.frameIndex = next;
            }
          else
            {
              int32_t group = wonSc / (int32_t) contention->GetScPerGroup ();
              uint64_t txSlot = dataStart + wonSc / scPerSlot;
              uint16_t subchannel = wonSc % scPerSlot;
              NS_ASSERT_MSG (subchannel + state.neededScs <= scPerSlot, "RCS: multi-SC grant crossed slot boundary");
              double delay = txSlot * m_slotDuration - state.genMs;
              if (delay > state.pdb)
                {
                  RcsLog (state.packetId, state.genMs, resolvedFrame, resolvedContentions,
                          3, wonSc, delay, group, state.priority, state.neededScs);
                  RcsDrop (poolIt, itBsr, 3, "rcs-late-win");
                  return;
                }

              // Slot of the SC in the MAC's frame / subframe numbering (1-based, 1024 frames of 10 slots)
              uint32_t slotIndex = ((frameNo - 1) * 10 + (subframeNo - 1) + (uint32_t) (txSlot - now)) % 10240;
              V2XSchedulingInfo tx;
              tx.m_rbStartPssch = subchannel * m_nsubCHsize;
              tx.m_rbLenPssch = state.neededScs * m_nsubCHsize;
              tx.m_rbStartPscch = subchannel * m_nsubCHsize;
              tx.m_rbLenPscch = m_nsubCHsize;
              tx.m_nextReservedFrame = slotIndex / 10 + 1;
              tx.m_nextReservedSubframe = slotIndex % 10 + 1;
              tx.m_ReEvaluationFrame = 0;     // guard !m_rcs prevents re-evaluation even with --AllSlots
              tx.m_ReEvaluationSubframe = 0;
              tx.m_EnableReEvaluation = true; // not announced before; matches MAC fresh-grant assertion
              tx.m_SelectionTrigger = COUNTER;
              tx.m_announced = false;

              V2XSidelinkGrant grant;
              grant.m_mcs = m_slGrantMcs;
              grant.m_tbSize = 0;             // computed when the packet is sent
              grant.m_TxNumber = 1;
              grant.m_TxIndex = 1;
              grant.m_RRI = itBsr->second.V2XPrsvp;
              grant.m_Cresel = 0;             // one shot: the grant expires after this transmission
              grant.m_grantTransmissions.insert (std::pair<uint16_t, V2XSchedulingInfo> (1, tx));
              poolIt->second.m_currentV2XGrant = grant;
              poolIt->second.m_V2X_grant_received = true;
              poolIt->second.m_V2X_grant_fresh = true;
              state.waiting = false;
              RcsLog (state.packetId, state.genMs, resolvedFrame, resolvedContentions,
                      0, wonSc, delay, group, state.priority, state.neededScs);
              return;
            }
        }
      else
        {
          uint64_t next = resolvedFrame + 1;
          double nextDelay = (next * frameSlots + contentionSlots) * m_slotDuration - state.genMs;
          if (nextDelay > state.pdb)
            {
              RcsLog (state.packetId, state.genMs, resolvedFrame, resolvedContentions,
                      2, -1, nextDelay, -1, state.priority, state.neededScs);
              RcsDrop (poolIt, itBsr, 2, "rcs-pdb-expired");
              return;
            }
          RcsLog (state.packetId, state.genMs, resolvedFrame, resolvedContentions,
                  1, -1, nextDelay, -1, state.priority, state.neededScs);
          state.waiting = true;
          state.frameIndex = next;
        }
    }

  if (!state.waiting)
    {
      return;
    }

  // 4. Register a waiting packet for its next contention frame, yielding only to higher-priority flows
  uint64_t targetFrame = std::max (state.frameIndex, (now + frameSlots - 1) / frameSlots);
  if (m_rcsHeld && m_rcsHeldDst != poolIt->first)
    {
      std::map <uint32_t, PoolInfo>::iterator heldIt = m_sidelinkTxPoolsMap.find (m_rcsHeldDst);
      NS_ASSERT (heldIt != m_sidelinkTxPoolsMap.end ());
      if (now < m_rcsHeldFrame * frameSlots && PendingPriority (poolIt->first) < PendingPriority (m_rcsHeldDst))
        {
          PoolInfo::RcsFlowState &held = heldIt->second.m_rcsState;
          contention->Unregister (m_rcsHeldFrame, m_rnti);
          double heldDelay = (m_rcsHeldFrame * frameSlots + contentionSlots) * m_slotDuration - held.genMs;
          RcsLog (held.packetId, held.genMs, m_rcsHeldFrame, held.contentions,
                  4, -1, heldDelay, -1, held.priority, held.neededScs);
          held.contended = false;
          held.waiting = true;
          held.frameIndex = m_rcsHeldFrame + 1;
          m_rcsHeld = false;
        }
      else
        {
          uint64_t earliestPossible = std::max (targetFrame, m_rcsHeldFrame + 1);
          double waitDelay = (earliestPossible * frameSlots + contentionSlots) * m_slotDuration - state.genMs;
          if (waitDelay > state.pdb)
            {
              RcsLog (state.packetId, state.genMs, earliestPossible, state.contentions,
                      5, -1, waitDelay, -1, state.priority, state.neededScs);
              RcsDrop (poolIt, itBsr, 5, "rcs-preempted-pdb");
            }
          return;
        }
    }

  double firstDelay = (targetFrame * frameSlots + contentionSlots) * m_slotDuration - state.genMs;
  if (firstDelay > state.pdb)
    {
      RcsLog (state.packetId, state.genMs, targetFrame, state.contentions,
              2, -1, firstDelay, -1, state.priority, state.neededScs);
      RcsDrop (poolIt, itBsr, 2, "rcs-pdb-expired");
      return;
    }

  RcsRegisterFlow (contention, poolIt, targetFrame);
}

void
NrV2XUeMac::RcsDrop (std::map <uint32_t, PoolInfo>::iterator poolIt,
                     std::map <SidelinkLcIdentifier, NistLteMacSapProvider::NistReportBufferNistStatusParameters>::iterator itBsr,
                     uint8_t reason, const std::string &dropReason)
{
  // Log unified MAC drop and ask RLC for the PDU so DoTransmitPdu discards it
  std::map <SidelinkLcIdentifier, NistLcInfo>::iterator it = m_slLcInfoMap.find (itBsr->first);
  NS_ASSERT_MSG (it != m_slLcInfoMap.end (), "RCS: no logical channel for the dropped packet");
  uint64_t droppedId = poolIt->second.m_rcsState.packetId;
  WriteMacDropLog (m_outputPath, m_rnti, itBsr->second, dropReason);
  m_rcsDiscard = true;
  (*it).second.macSapUser->NotifyTxOpportunity (itBsr->second.txQueueSize + 10, 0, 0);
  m_rcsDiscard = false;
  itBsr->second.txQueueSize = 0;
  itBsr->second.alreadyUESelected = false;
  poolIt->second.m_rcsState = PoolInfo::RcsFlowState ();
  NS_LOG_INFO ("RCS: UE " << m_rnti << " dropped packet " << droppedId << " (reason " << (int) reason << ")");
}

void
NrV2XUeMac::RcsLog (uint64_t packetId, double genTime, uint64_t frame, uint32_t contentions,
                    uint8_t outcome, int32_t sc, double delay, int32_t group, uint8_t priority, uint16_t neededScs)
{
  if (!s_rcsLog.is_open ())
    {
      s_rcsLog.open ((m_outputPath + "RcsLog.txt").c_str (), std::ios_base::app);
      Simulator::ScheduleDestroy (&NrV2XUeMac::RcsCloseLog);
    }
  // time, node, packet, generation time (ms), frame, contention, outcome, SC, delay (ms),
  // group, SL priority, sub-channels needed
  // outcome 0: won SC, sent at genTime + delay; 1: lost, contends again; 2: lost/expired before
  // contention fits PDB (dropped); 3: won an SC after PDB (dropped); 4: yielded frame contention
  // to higher-priority flow; 5: dropped while waiting for another flow holding contention
  s_rcsLog << Simulator::Now ().GetSeconds () << "," << m_rnti << "," << packetId << "," << genTime << ","
           << frame << "," << contentions << "," << (int) outcome << "," << sc << "," << delay << ","
           << group << "," << (int) priority << "," << neededScs << "\n";
}

void
NrV2XUeMac::RcsCloseLog (void)
{
  if (s_rcsLog.is_open ())
    {
      s_rcsLog.close ();
    }
}

} // namespace ns3
