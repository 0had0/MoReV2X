/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * Unit tests of the facilities module (docs/designs/etsi-facilities.md section 8).
 * Run: ./test.py --nowaf -s facilities
 */

#include <ns3/test.h>
#include <ns3/optional.h>
#include <ns3/facilities-helper.h>

#include <string>

using namespace ns3;

class OptionalTestCase : public TestCase
{
public:
  OptionalTestCase () : TestCase ("Optional: absent by default, set, clear, compare") {}

private:
  virtual void DoRun (void)
  {
    Optional<int> lane;
    NS_TEST_ASSERT_MSG_EQ (lane.IsAvailable (), false, "absent by default");
    lane.Set (2);
    NS_TEST_ASSERT_MSG_EQ (lane.IsAvailable (), true, "available after Set");
    NS_TEST_ASSERT_MSG_EQ (lane.Get (), 2, "value kept");
    Optional<int> other (2);
    NS_TEST_ASSERT_MSG_EQ ((lane == other), true, "equal values compare equal");
    lane.Clear ();
    NS_TEST_ASSERT_MSG_EQ (lane.IsAvailable (), false, "absent after Clear");
    NS_TEST_ASSERT_MSG_EQ ((lane != other), true, "absent differs from present");
    Optional<std::string> road;
    NS_TEST_ASSERT_MSG_EQ ((road == Optional<std::string> ()), true, "two absent items are equal");
  }
};

class HelperSkeletonTestCase : public TestCase
{
public:
  HelperSkeletonTestCase () : TestCase ("FacilitiesHelper: default stream base 100000") {}

private:
  virtual void DoRun (void)
  {
    FacilitiesHelper helper;
    NS_TEST_ASSERT_MSG_EQ (helper.GetStreamBase (), 100000, "--FacStreamBase default");
    helper.SetStreamBase (7);
    NS_TEST_ASSERT_MSG_EQ (helper.GetStreamBase (), 7, "stream base set");
  }
};

class FacilitiesTestSuite : public TestSuite
{
public:
  FacilitiesTestSuite () : TestSuite ("facilities", UNIT)
  {
    AddTestCase (new OptionalTestCase, TestCase::QUICK);
    AddTestCase (new HelperSkeletonTestCase, TestCase::QUICK);
  }
};

static FacilitiesTestSuite g_facilitiesTestSuite;
