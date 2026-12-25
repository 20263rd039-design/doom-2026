#!/bin/bash
# convert.sh <iqe2mdl> <unvanquished players dir> <out dir> <weapons dir>
C=$1; D=$2; O=$3; W=$4
export GUN="$W/shotgun/tpshotgun.md3"
c() { "$C" "$D/$1/$1.iqe" "$O/$2.mdl" "$3" "${@:4}" | head -1; }
c human_male soldado 0.2 stand walk run attack die death2 raise land &
c human_bsuit pesado 0.037 idle walk run attack pain die &
c level0 arana 0 stand walk run attack attack2 pain1 die die2 &
c level1 mantis 0 stand walk run attack attack2 pain die die2 &
c level2 marauder 0 stand walk run attack attack2 pain1 die die2 &
c level3 dragoon 0 stand walk run attack attack2 pain die &
c level4 tyrant 0 stand walk run attack attack2 charge pain1 die die2 &
w() { PARTS=1 "$C" "$W/$1" "$O/$2.mdl" 0 "${@:3}" | grep -vE '^  \['; }
w blaster/blaster_view.md5mesh a_pistola idle fire raise lower
w shotgun/shotgun_view.md5mesh a_escopeta idle fire reload raise lower
w lcannon/lcannon_view.md5mesh a_bfg idle fire fire2 reload raise lower
w prifle/prifle_view.iqe a_plasma idle fire raise lower
w chaingun/chaingun_view.iqe a_ametralladora idle fire raise lower
w psaw/psaw_view.iqe a_motosierra idle fire raise lower
w rl/v_rl.md3 a_cohetes
wait
