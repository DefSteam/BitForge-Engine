bitforge-source 2
asset 3300 library "Recoverable conversions"
graph 3301 function "Truncate or report fallback"
  node 3302 "entry"
    pin 3303 exec-out "then" "" ""
    endpin
    pin 3304 data-out "number" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 3305 "local"
    pin 3306 data-in "initial" "i32" "17"
    endpin
    pin 3307 data-out "value" "i32" ""
    endpin
  endnode
  node 3308 "try_convert"
    meta "result" "3305"
    pin 3309 exec-in "in" "" ""
    endpin
    pin 3310 data-in "input" "f64" ""
    endpin
    pin 3311 exec-out "success" "" ""
    endpin
    pin 3312 exec-out "failure" "" ""
    endpin
  endnode
  node 3313 "return"
    pin 3314 exec-in "in" "" ""
    endpin
    pin 3315 data-in "value" "i32" ""
    endpin
  endnode
  node 3316 "return"
    pin 3317 exec-in "in" "" ""
    endpin
    pin 3318 data-in "value" "i32" ""
    endpin
  endnode
  node 3319 "subtract"
    pin 3320 data-in "left" "i32" "0"
    endpin
    pin 3321 data-in "right" "i32" ""
    endpin
    pin 3322 data-out "value" "i32" ""
    endpin
  endnode
  edge 3303 3309
  edge 3304 3310
  edge 3307 3315
  edge 3307 3321
  edge 3311 3314
  edge 3312 3317
  edge 3322 3318
endgraph
graph 3341 function "Use an unsigned fallback"
  node 3342 "entry"
    pin 3343 exec-out "then" "" ""
    endpin
    pin 3344 data-out "number" "i64" ""
      meta "index" "0"
    endpin
  endnode
  node 3345 "local"
    pin 3346 data-in "initial" "u64" "18446744073709551615"
    endpin
    pin 3347 data-out "value" "u64" ""
    endpin
  endnode
  node 3348 "try_convert"
    meta "result" "3345"
    pin 3349 exec-in "in" "" ""
    endpin
    pin 3350 data-in "input" "i64" ""
    endpin
    pin 3351 exec-out "success" "" ""
    endpin
    pin 3352 exec-out "failure" "" ""
    endpin
  endnode
  node 3353 "return"
    pin 3354 exec-in "in" "" ""
    endpin
    pin 3355 data-in "value" "u64" ""
    endpin
  endnode
  edge 3343 3349
  edge 3344 3350
  edge 3347 3355
  edge 3351 3354
  edge 3352 3354
endgraph
