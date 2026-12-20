#!/bin/zsh
# to_vita.sh data|vpk|check [address]: the port onto a Vita whose VitaShell has its FTP server open (default 172.20.10.3:1337).
#   vpk    port/build/sc76.vpk as ux0:/downloads/SuperChix76.vpk (to be installed by hand in VitaShell)
#   data   the game's files and the disc image as ux0:/data/SuperChix76/. Refuses when that folder exists: there are saves in it.
#   check  reads everything back and compares it with what was sent
setopt null_glob; cd "${0:A:h}/.."; V=ftp://${2:-172.20.10.3:1337}; S=emu/portable/fs/ux0/data/SuperChix76; R=ux0:/data/SuperChix76; T=port/tmp/to_vita; mkdir -p $T
files() { (cd $S; find . -type f ! -path './windows/*' ! -path './disc/*' ! -name sc76.log ! -name sc76.cfg ! -name input.txt ! -name registry.txt ! -name '.DS_Store' | sed 's#^\./##' | LC_ALL=C sort); }
quoted() { local s=${1//\%/%25}; s=${s// /%20}; s=${s//\#/%23}; s=${s//\[/%5B}; s=${s//\]/%5D}; print -r -- $s; }
case $1 in
vpk)
  curl -s -S --connect-timeout 10 -T port/build/sc76.vpk "$V/ux0:/downloads/SuperChix76.vpk" && curl -s -S -o $T/back.vpk "$V/ux0:/downloads/SuperChix76.vpk" && cmp port/build/sc76.vpk $T/back.vpk && echo "package sent, the same on the Vita: $(md5 -q $T/back.vpk)"; rm -f $T/back.vpk;;
data)
  curl -s --connect-timeout 10 "$V/ux0:/data/" | grep -q ' SuperChix76$' && { echo "$R is there already"; exit 1; }
  { (cd $S; find . -type d ! -path './windows*' ! -path './disc' | sed 's#^\.##' | LC_ALL=C sort) | while read -r d; do echo "quote = \"MKD $R$d\""; done; echo "url = \"$V/\""; echo "output = \"/dev/null\""; } > $T/dirs.cfg
  curl -s -S --connect-timeout 10 -K $T/dirs.cfg || { echo "could not make the folders"; exit 1; }
  files | while read -r f; do echo "upload-file = \"$S/$f\""; echo "url = \"$V/$R/$(quoted $f)\""; done > $T/put.cfg
  curl -s -S --ftp-method nocwd --connect-timeout 10 --retry 3 -K $T/put.cfg && echo "sent $(files | wc -l | tr -d ' ') files";;
check)
  rm -rf $T/back; mkdir -p $T/back; files | while read -r f; do echo "output = \"$T/back/$f\""; echo "url = \"$V/$R/$(quoted $f)\""; done > $T/get.cfg
  curl -s -S --create-dirs --ftp-method nocwd --connect-timeout 10 --retry 3 -K $T/get.cfg
  bad=0; n=0; while read -r f; do n=$((n+1)); cmp -s "$S/$f" "$T/back/$f" || { bad=$((bad+1)); echo "differs: $f"; }; done < <(files); echo "$n files compared, $bad differ"; rm -rf $T/back;;
*) sed -n 2,5p $0;;
esac
