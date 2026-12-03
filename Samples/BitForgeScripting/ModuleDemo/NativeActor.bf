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
    meta "result" "6187382519971469302"
    meta "type" "5501781180575623304"
    pin 6187382519971469254 exec-in "in" "" ""
    endpin
    pin 6187382519971469300 data-in "arg0" "u32" "7"
    endpin
    pin 6187382519971469255 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469256 "return"
    pin 6187382519971469257 exec-in "in" "" ""
    endpin
  endnode
  node 6187382519971469302 "local"
    pin 6187382519971469303 data-in "initial" "u32" "0"
    endpin
    pin 6187382519971469304 data-out "value" "u32" ""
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
    meta "result" "6187382519971469269"
    meta "type" "5501781180575623304"
    pin 6187382519971469264 exec-in "in" "" ""
    endpin
    pin 6187382519971469301 data-in "arg0" "u32" "7"
    endpin
    pin 6187382519971469265 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469269 "local"
    pin 6187382519971469270 data-in "initial" "u32" "0"
    endpin
    pin 6187382519971469271 data-out "value" "u32" ""
    endpin
  endnode
  node 6187382519971469266 "return"
    pin 6187382519971469267 exec-in "in" "" ""
    endpin
    pin 6187382519971469268 data-in "value" "u32" ""
    endpin
  endnode
  edge 6187382519971469262 6187382519971469264
  edge 6187382519971469265 6187382519971469267
  edge 6187382519971469271 6187382519971469268
endgraph
graph 6187382519971469280 function "Set and read campaign points"
  node 6187382519971469281 "entry"
    pin 6187382519971469282 exec-out "then" "" ""
    endpin
    pin 6187382519971469283 data-out "value" "u32" ""
      meta "index" "0"
    endpin
  endnode
  node 6187382519971469284 "property_set"
    meta "member" "2458984354307108975"
    meta "type" "5501781180575623304"
    pin 6187382519971469285 exec-in "in" "" ""
    endpin
    pin 6187382519971469286 data-in "arg0" "u32" ""
    endpin
    pin 6187382519971469287 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469288 "local"
    pin 6187382519971469289 data-in "initial" "u32" "0"
    endpin
    pin 6187382519971469290 data-out "value" "u32" ""
    endpin
  endnode
  node 6187382519971469291 "property_get"
    meta "member" "2458984354307108975"
    meta "result" "6187382519971469288"
    meta "type" "5501781180575623304"
    pin 6187382519971469292 exec-in "in" "" ""
    endpin
    pin 6187382519971469293 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469294 "return"
    pin 6187382519971469295 exec-in "in" "" ""
    endpin
    pin 6187382519971469296 data-in "value" "u32" ""
    endpin
  endnode
  edge 6187382519971469282 6187382519971469285
  edge 6187382519971469283 6187382519971469286
  edge 6187382519971469287 6187382519971469292
  edge 6187382519971469293 6187382519971469295
  edge 6187382519971469290 6187382519971469296
endgraph
graph 6187382519971469310 function "Count campaign actors"
  node 6187382519971469311 "entry"
    pin 6187382519971469312 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469313 "native"
    meta "member" "13255097298400079661"
    meta "result" "6187382519971469320"
    meta "type" "5501781180575623304"
    pin 6187382519971469314 exec-in "in" "" ""
    endpin
    pin 6187382519971469315 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469320 "local"
    pin 6187382519971469321 data-in "initial" "u32" "0"
    endpin
    pin 6187382519971469322 data-out "value" "u32" ""
    endpin
  endnode
  node 6187382519971469316 "return"
    pin 6187382519971469317 exec-in "in" "" ""
    endpin
    pin 6187382519971469318 data-in "value" "u32" ""
    endpin
  endnode
  edge 6187382519971469312 6187382519971469314
  edge 6187382519971469315 6187382519971469317
  edge 6187382519971469322 6187382519971469318
endgraph
graph 6187382519971469330 function "Find first campaign actor"
  node 6187382519971469331 "entry"
    pin 6187382519971469332 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469333 "native"
    meta "member" "9134602840070932376"
    meta "result" "6187382519971469340"
    meta "type" "5501781180575623304"
    pin 6187382519971469334 exec-in "in" "" ""
    endpin
    pin 6187382519971469335 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469340 "local"
    pin 6187382519971469341 data-in "initial" "object" "null"
    endpin
    pin 6187382519971469342 data-out "value" "object" ""
    endpin
  endnode
  node 6187382519971469336 "return"
    pin 6187382519971469337 exec-in "in" "" ""
    endpin
    pin 6187382519971469338 data-in "value" "object" ""
    endpin
  endnode
  edge 6187382519971469332 6187382519971469334
  edge 6187382519971469335 6187382519971469337
  edge 6187382519971469342 6187382519971469338
endgraph
graph 6187382519971469350 function "Verify queried campaign actor"
  node 6187382519971469351 "entry"
    pin 6187382519971469352 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469353 "native"
    meta "member" "9134602840070932376"
    meta "result" "6187382519971469356"
    meta "type" "5501781180575623304"
    pin 6187382519971469354 exec-in "in" "" ""
    endpin
    pin 6187382519971469355 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469356 "local"
    pin 6187382519971469357 data-in "initial" "object" "null"
    endpin
    pin 6187382519971469358 data-out "value" "object" ""
    endpin
  endnode
  node 6187382519971469359 "native"
    meta "member" "11538539477638006069"
    meta "result" "6187382519971469363"
    meta "type" "5501781180575623304"
    pin 6187382519971469360 exec-in "in" "" ""
    endpin
    pin 6187382519971469361 data-in "arg0" "object" ""
    endpin
    pin 6187382519971469362 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469363 "local"
    pin 6187382519971469364 data-in "initial" "bool" "false"
    endpin
    pin 6187382519971469365 data-out "value" "bool" ""
    endpin
  endnode
  node 6187382519971469367 "return"
    pin 6187382519971469368 exec-in "in" "" ""
    endpin
    pin 6187382519971469369 data-in "value" "bool" ""
    endpin
  endnode
  edge 6187382519971469352 6187382519971469354
  edge 6187382519971469355 6187382519971469360
  edge 6187382519971469358 6187382519971469361
  edge 6187382519971469362 6187382519971469368
  edge 6187382519971469365 6187382519971469369
endgraph
graph 6187382519971469400 function "Check supplied campaign actor"
  node 6187382519971469401 "entry"
    pin 6187382519971469402 exec-out "then" "" ""
    endpin
    pin 6187382519971469403 data-out "actor" "object" ""
      meta "index" "0"
    endpin
  endnode
  node 6187382519971469404 "native"
    meta "member" "11538539477638006069"
    meta "result" "6187382519971469410"
    meta "type" "5501781180575623304"
    pin 6187382519971469405 exec-in "in" "" ""
    endpin
    pin 6187382519971469406 data-in "arg0" "object" ""
    endpin
    pin 6187382519971469407 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469410 "local"
    pin 6187382519971469411 data-in "initial" "bool" "false"
    endpin
    pin 6187382519971469412 data-out "value" "bool" ""
    endpin
  endnode
  node 6187382519971469408 "return"
    pin 6187382519971469409 exec-in "in" "" ""
    endpin
    pin 6187382519971469413 data-in "value" "bool" ""
    endpin
  endnode
  edge 6187382519971469402 6187382519971469405
  edge 6187382519971469403 6187382519971469406
  edge 6187382519971469407 6187382519971469409
  edge 6187382519971469412 6187382519971469413
endgraph
graph 6187382519971469420 function "Normalize campaign label"
  node 6187382519971469421 "entry"
    pin 6187382519971469422 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469423 "native"
    meta "member" "18288590456239567175"
    meta "result" "6187382519971469430"
    meta "type" "5501781180575623304"
    pin 6187382519971469424 exec-in "in" "" ""
    endpin
    pin 6187382519971469425 data-in "arg0" "string" "campaign"
    endpin
    pin 6187382519971469426 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469430 "local"
    pin 6187382519971469431 data-in "initial" "string" ""
    endpin
    pin 6187382519971469432 data-out "value" "string" ""
    endpin
  endnode
  node 6187382519971469427 "return"
    pin 6187382519971469428 exec-in "in" "" ""
    endpin
    pin 6187382519971469429 data-in "value" "string" ""
    endpin
  endnode
  edge 6187382519971469422 6187382519971469424
  edge 6187382519971469426 6187382519971469428
  edge 6187382519971469432 6187382519971469429
endgraph
graph 6187382519971469440 function "Add campaign points overloads"
  node 6187382519971469441 "entry"
    pin 6187382519971469442 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469443 "native"
    meta "member" "16782165815403036732"
    meta "result" "6187382519971469449"
    meta "type" "5501781180575623304"
    pin 6187382519971469444 exec-in "in" "" ""
    endpin
    pin 6187382519971469446 data-in "arg0" "u32" "7"
    endpin
    pin 6187382519971469445 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469449 "local"
    pin 6187382519971469450 data-in "initial" "u32" "0"
    endpin
    pin 6187382519971469451 data-out "value" "u32" ""
    endpin
  endnode
  node 6187382519971469452 "native"
    meta "member" "16064852137867053304"
    meta "result" "6187382519971469456"
    meta "type" "5501781180575623304"
    pin 6187382519971469453 exec-in "in" "" ""
    endpin
    pin 6187382519971469454 data-in "arg0" "i32" "-3"
    endpin
    pin 6187382519971469455 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469456 "local"
    pin 6187382519971469457 data-in "initial" "i32" "0"
    endpin
    pin 6187382519971469458 data-out "value" "i32" ""
    endpin
  endnode
  node 6187382519971469460 "return"
    pin 6187382519971469461 exec-in "in" "" ""
    endpin
    pin 6187382519971469462 data-in "value" "i32" ""
    endpin
  endnode
  edge 6187382519971469442 6187382519971469444
  edge 6187382519971469445 6187382519971469453
  edge 6187382519971469455 6187382519971469461
  edge 6187382519971469458 6187382519971469462
endgraph
graph 6187382519971469470 function "Count non-actor scene entities"
  node 6187382519971469471 "entry"
    pin 6187382519971469472 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469473 "native"
    meta "member" "2471271873947339516"
    meta "result" "6187382519971469480"
    meta "type" "5501781180575623304"
    pin 6187382519971469474 exec-in "in" "" ""
    endpin
    pin 6187382519971469475 exec-out "then" "" ""
    endpin
  endnode
  node 6187382519971469480 "local"
    pin 6187382519971469481 data-in "initial" "u32" "0"
    endpin
    pin 6187382519971469482 data-out "value" "u32" ""
    endpin
  endnode
  node 6187382519971469476 "return"
    pin 6187382519971469477 exec-in "in" "" ""
    endpin
    pin 6187382519971469478 data-in "value" "u32" ""
    endpin
  endnode
  edge 6187382519971469472 6187382519971469474
  edge 6187382519971469475 6187382519971469477
  edge 6187382519971469482 6187382519971469478
endgraph
