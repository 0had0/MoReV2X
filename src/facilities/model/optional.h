/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * Optional data item of an ETSI message, C++11 (no std::optional before C++17).
 * Same role as OptionalDataItem in VaN3Twin src/automotive/model/Facilities/asn_utils.h
 * (see src/facilities/NOTICE); written anew, no code copied.
 */
#ifndef FACILITIES_OPTIONAL_H
#define FACILITIES_OPTIONAL_H

#include <ns3/assert.h>

namespace ns3 {

template <typename T>
class Optional
{
public:
  Optional () : m_available (false), m_value () {}
  explicit Optional (const T &value) : m_available (true), m_value (value) {}

  bool IsAvailable (void) const { return m_available; }

  const T &Get (void) const
  {
    NS_ASSERT_MSG (m_available, "Optional::Get on an absent item");
    return m_value;
  }

  void Set (const T &value)
  {
    m_value = value;
    m_available = true;
  }

  void Clear (void)
  {
    m_value = T ();
    m_available = false;
  }

  bool operator== (const Optional &other) const
  {
    return m_available == other.m_available && (!m_available || m_value == other.m_value);
  }
  bool operator!= (const Optional &other) const { return !(*this == other); }

private:
  bool m_available;
  T m_value;
};

} // namespace ns3

#endif // FACILITIES_OPTIONAL_H
