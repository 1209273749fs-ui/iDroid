# SPDX-License-Identifier: GPL-3.0-or-later
# Read cumulative samples, including the last one before the gestures.
# Output one record per interval, never the raw line. Timings may overlap.
function number(s, suffix) {
  sub(suffix "$", "", s)
  if (s !~ /^[0-9]+([.][0-9]+)?$/) bad=1
  return s+0
}
function value(s, key, suffix) {
  if (index(s, key "=")!=1) bad=1
  return number(substr(s,length(key)+2),suffix)
}
$1=="m2v-slabs" && $2=="cumulative" && $3=="at" {
  if ($5!="ms:" || $12!="|" || $13!="now:") {bad=1; exit}
  t=number($4,"")
  if (split($7,m,"/")!=3 || split($9,a,"/")!=3 || split($14,p,"/")!=2) {bad=1; exit}
  misses=value(m[1],"miss",""); waitms=number(m[3],"ms")
  blocks=value(a[1],"made",""); made=number(a[2],"MiB"); build=number(a[3],"ms")
  failed=value($10,"failed","")
  pool=number(p[2],"MiB"); spare=value($15,"free","MiB")
  exact=-1
  for (i=16;i<=NF;i++) if ($i ~ /^exact=/) {
    if (exact!=-1 || $i !~ /^exact=[0-9]+$/) bad=1
    exact=value($i,"exact","")
  }
  if ((require_exact && exact<0) || (seen && ((exact<0)!=(oe<0) || exact<oe))) {bad=1; exit}
  paced=-1
  for (i=16;i<=NF;i++) if ($i ~ /^paced=/) {
    if (paced!=-1 || $i !~ /^paced=[0-9]+$/) bad=1
    paced=value($i,"paced","")
  }
  if (bad || spare>pool || paced>blocks || (require_pace && paced<0)) {bad=1; exit}
  if (seen && ((paced<0)!=(op<0) || paced<op || paced-op>blocks-ob)) {bad=1; exit}
  if (seen) {
    if (t<=last || misses<om || waitms<ow || blocks<ob || made<oa || build<oc || failed<ofail) {bad=1; exit}
    printf "span_ms=%.0f misses=%d miss_ms=%.1f blocks=%d made_mib=%d build_ms=%.1f failed=%d pool_mib=%d free_mib=%d start_pool_mib=%d start_free_mib=%d paced=%s paced_before=%s exact=%s exact_before=%s\n",t-last,misses-om,waitms-ow,blocks-ob,made-oa,build-oc,failed-ofail,pool,spare,oldpool,oldfree,(paced<0 ? "NA" : paced-op),(paced<0 ? "NA" : op),(exact<0 ? "NA" : exact-oe),(exact<0 ? "NA" : oe)
  }
  oldpool=pool; oldfree=spare; op=paced; oe=exact
  seen++; last=t; om=misses; ow=waitms; ob=blocks; oa=made; oc=build; ofail=failed
}
END {if (bad || seen<2) exit 1}
