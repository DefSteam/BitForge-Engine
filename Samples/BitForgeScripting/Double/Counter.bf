bitforge-source 2
asset 1800 class "Double precision counter"
member 1850 variable "count" "f64" "1.0000000000000002"
endmember
graph 1801 event "Copy double precision count"
  node 1802 "entry"
    pin 1803 exec-out "then" "" ""
    endpin
  endnode
  node 1804 "local"
    pin 1805 data-in "initial" "f64" "0"
    endpin
    pin 1806 data-out "value" "f64" ""
    endpin
  endnode
  node 1807 "member_get"
    meta "member" "1850"
    meta "result" "1804"
    pin 1808 exec-in "in" "" ""
    endpin
    pin 1809 exec-out "then" "" ""
    endpin
  endnode
  node 1810 "member_set"
    meta "member" "1850"
    pin 1811 exec-in "in" "" ""
    endpin
    pin 1812 data-in "arg0" "f64" ""
    endpin
    pin 1813 exec-out "then" "" ""
    endpin
  endnode
  node 1814 "return"
    pin 1815 exec-in "in" "" ""
    endpin
  endnode
  edge 1803 1808
  edge 1806 1812
  edge 1809 1811
  edge 1813 1815
endgraph
