#!/usr/bin/env bash
# Sets up ROS 2 networking between this machine and the other one (PC <-> Pi).
# SOURCE it on BOTH machines, giving the IP address of the OTHER machine:
#
#   PC:  source robot_link.bash <pi-ip>
#   Pi:  source robot_link.bash <pc-ip>
#
# Optional: ROS_DOMAIN_ID (default 10) and LINK_IFACE (e.g. wlan0, to force the
# network interface). Uses CycloneDDS with unicast discovery, which is much more
# reliable over Wi-Fi than the default multicast discovery.
#
# Needs: sudo apt install ros-jazzy-rmw-cyclonedds-cpp

_peer="$1"
if [ -z "$_peer" ]; then
  echo "usage: source robot_link.bash <ip-of-the-other-machine>" >&2
  return 1 2>/dev/null || exit 1
fi

_cfg="$HOME/.ros/cyclonedds_agv.xml"
mkdir -p "$HOME/.ros"
if [ -n "$LINK_IFACE" ]; then
  _if="<NetworkInterface name=\"$LINK_IFACE\" multicast=\"default\"/>"
else
  _if='<NetworkInterface autodetermine="true" priority="default" multicast="default"/>'
fi
cat > "$_cfg" <<XML
<CycloneDDS xmlns="https://cdds.io/config">
  <Domain Id="any">
    <General>
      <Interfaces>$_if</Interfaces>
      <AllowMulticast>spdp</AllowMulticast>
    </General>
    <Discovery>
      <ParticipantIndex>auto</ParticipantIndex>
      <MaxAutoParticipantIndex>50</MaxAutoParticipantIndex>
      <Peers><Peer address="$_peer"/></Peers>
    </Discovery>
  </Domain>
</CycloneDDS>
XML

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-10}"
export RMW_IMPLEMENTATION=rmw_cyclonedds_cpp
export CYCLONEDDS_URI="file://$_cfg"
unset ROS_LOCALHOST_ONLY ROS_AUTOMATIC_DISCOVERY_RANGE

echo "ROS link: domain=$ROS_DOMAIN_ID rmw=$RMW_IMPLEMENTATION peer=$_peer"
unset _peer _cfg _if
