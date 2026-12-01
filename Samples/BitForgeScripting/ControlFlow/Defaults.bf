bitforge-source 2
asset 1300 library "Function defaults"
graph 1301 function "Add three values"
  node 1302 "entry"
    pin 1303 exec-out "then" "" ""
    endpin
    pin 1304 data-out "first" "u32" ""
      meta "index" "0"
    endpin
    pin 1305 data-out "second" "u32" ""
      meta "default" "7"
      meta "index" "1"
    endpin
    pin 1306 data-out "third" "u32" ""
      meta "default" "5"
      meta "index" "2"
    endpin
  endnode
  node 1307 "add"
    pin 1308 data-in "left" "u32" ""
    endpin
    pin 1309 data-in "right" "u32" ""
    endpin
    pin 1310 data-out "value" "u32" ""
    endpin
  endnode
  node 1311 "add"
    pin 1312 data-in "left" "u32" ""
    endpin
    pin 1313 data-in "right" "u32" ""
    endpin
    pin 1314 data-out "value" "u32" ""
    endpin
  endnode
  node 1315 "return"
    pin 1316 exec-in "in" "" ""
    endpin
    pin 1317 data-in "value" "u32" ""
    endpin
  endnode
  edge 1303 1316
  edge 1304 1308
  edge 1305 1309
  edge 1306 1313
  edge 1310 1312
  edge 1314 1317
endgraph
graph 1341 function "Use both defaults"
  node 1342 "entry"
    pin 1343 exec-out "then" "" ""
    endpin
  endnode
  node 1344 "local"
    pin 1345 data-in "initial" "u32" "0"
    endpin
    pin 1346 data-out "value" "u32" ""
    endpin
  endnode
  node 1347 "call"
    meta "graph" "1301"
    meta "result" "1344"
    pin 1348 exec-in "in" "" ""
    endpin
    pin 1349 data-in "arg0" "u32" "30"
    endpin
    pin 1350 exec-out "then" "" ""
    endpin
  endnode
  node 1356 "return"
    pin 1357 exec-in "in" "" ""
    endpin
    pin 1358 data-in "value" "u32" ""
    endpin
  endnode
  edge 1343 1348
  edge 1346 1358
  edge 1350 1357
endgraph
graph 1381 function "Override second value"
  node 1382 "entry"
    pin 1383 exec-out "then" "" ""
    endpin
  endnode
  node 1384 "local"
    pin 1385 data-in "initial" "u32" "0"
    endpin
    pin 1386 data-out "value" "u32" ""
    endpin
  endnode
  node 1387 "call"
    meta "graph" "1301"
    meta "result" "1384"
    pin 1388 exec-in "in" "" ""
    endpin
    pin 1389 data-in "arg0" "u32" "30"
    endpin
    pin 1390 exec-out "then" "" ""
    endpin
    pin 1391 data-in "arg1" "u32" "8"
    endpin
    pin 1392 data-in "arg2" "u32" ""
    endpin
  endnode
  node 1396 "return"
    pin 1397 exec-in "in" "" ""
    endpin
    pin 1398 data-in "value" "u32" ""
    endpin
  endnode
  edge 1383 1388
  edge 1386 1398
  edge 1390 1397
endgraph
