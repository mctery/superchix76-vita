#!/bin/zsh
# get.sh: download JDK and Ghidra from their official releases, check SHA-256, unpack beside this folder.
cd "${0:A:h}"
curl -fsSL -C - -o jdk.tar.gz 'https://github.com/adoptium/temurin25-binaries/releases/download/jdk-25.0.5.1%2B2/OpenJDK25U-jdk_aarch64_mac_hotspot_25.0.5.1_2.tar.gz' &
curl -fsSL -C - -o ghidra.zip 'https://github.com/NationalSecurityAgency/ghidra/releases/download/Ghidra_12.2_build/ghidra_12.2_PUBLIC_20261016.zip' &
wait
echo '248353ea41be39d5d2c1c67c7ce0ae4d1668966aacd0c5308464bc1be42f677b  jdk.tar.gz
2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67  ghidra.zip' | shasum -a 256 -c || exit 1
mkdir -p ../jdk ../ghidra && tar xzf jdk.tar.gz -C ../jdk && unzip -q -o ghidra.zip -d ../ghidra && ls -d ../jdk/* ../ghidra/*
