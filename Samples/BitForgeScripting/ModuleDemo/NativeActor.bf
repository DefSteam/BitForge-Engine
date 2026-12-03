bitforge-source 2
asset 6187382519971469249 class "Native module actor"
meta "native_base" "5501781180575623304"
graph 6187382519971469250 event "Apply campaign points"
  node 6187382519971469251 "entry"
    pin 6187382519971469252 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469253 "native"
    meta "member" "16782165815403036732"
    meta "type" "5501781180575623304"
    pin 6187382519971469254 exec-in "in" "" ""
    endpin
    pin 6187382519971469255 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469256 "return"
    pin 6187382519971469257 exec-in "in" "" ""
    endpin
  endnode
  edge 6187382519971469252 6187382519971469254
  edge 6187382519971469255 6187382519971469257
endgraph
graph 6187382519971469260 function "Apply points from a function"
  node 6187382519971469261 "entry"
    pin 6187382519971469262 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469263 "native"
    meta "member" "16782165815403036732"
    meta "type" "5501781180575623304"
    pin 6187382519971469264 exec-in "in" "" ""
    endpin
    pin 6187382519971469265 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469266 "return"
    pin 6187382519971469267 exec-in "in" "" ""
    endpin
    pin 6187382519971469268 data-in "value" "i32" "7"
    endpin
  endnode
  edge 6187382519971469262 6187382519971469264
  edge 6187382519971469265 6187382519971469267
endgraph
