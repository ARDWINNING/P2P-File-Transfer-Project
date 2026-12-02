#!/bin/bash

while read peerId host port hasFile
do
    echo "Starting peer $peerId"
    ./peerProcess "$peerId" &
    sleep 1
done < PeerInfo.cfg

wait
echo "All peer processes have exited"
sha256sum peer_*/TheFile.dat
