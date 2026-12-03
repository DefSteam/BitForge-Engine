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
graph 3361 function "Try a fallible function"
  node 3362 "entry"
    pin 3363 exec-out "then" "" ""
    endpin
    pin 3364 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 3365 "local"
    pin 3366 data-in "initial" "i32" "17"
    endpin
    pin 3367 data-out "value" "i32" ""
    endpin
  endnode
  node 3368 "try_call"
    meta "graph" "3401"
    meta "result" "3365"
    pin 3369 exec-in "in" "" ""
    endpin
    pin 3370 data-in "arg0" "i32" ""
    endpin
    pin 3371 exec-out "success" "" ""
    endpin
    pin 3372 exec-out "failure" "" ""
    endpin
  endnode
  node 3373 "return"
    pin 3374 exec-in "in" "" ""
    endpin
    pin 3375 data-in "value" "i32" ""
    endpin
  endnode
  node 3376 "return"
    pin 3377 exec-in "in" "" ""
    endpin
    pin 3378 data-in "value" "i32" ""
    endpin
  endnode
  node 3379 "subtract"
    pin 3380 data-in "left" "i32" "0"
    endpin
    pin 3383 data-in "right" "i32" ""
    endpin
    pin 3384 data-out "value" "i32" ""
    endpin
  endnode
  edge 3363 3369
  edge 3364 3370
  edge 3367 3375
  edge 3367 3383
  edge 3371 3374
  edge 3372 3377
  edge 3384 3378
endgraph
graph 3401 function "Forward to a fallible function"
  node 3402 "entry"
    pin 3403 exec-out "then" "" ""
    endpin
    pin 3404 data-out "divisor" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 3405 "local"
    pin 3406 data-in "initial" "i32" "0"
    endpin
    pin 3407 data-out "value" "i32" ""
    endpin
  endnode
  node 3408 "call"
    meta "graph" "3381"
    meta "result" "3405"
    pin 3409 exec-in "in" "" ""
    endpin
    pin 3410 data-in "arg0" "i32" ""
    endpin
    pin 3411 exec-out "then" "" ""
    endpin
  endnode
  node 3412 "return"
    pin 3413 exec-in "in" "" ""
    endpin
    pin 3414 data-in "value" "i32" ""
    endpin
  endnode
  edge 3403 3409
  edge 3404 3410
  edge 3407 3414
  edge 3411 3413
endgraph
graph 3381 function "May fail by division"
  node 3382 "entry"
    pin 3385 exec-out "then" "" ""
    endpin
    pin 3386 data-out "divisor" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 3387 "divide"
    pin 3388 data-in "left" "i32" "10"
    endpin
    pin 3389 data-in "right" "i32" ""
    endpin
    pin 3390 data-out "value" "i32" ""
    endpin
  endnode
  node 3391 "return"
    pin 3392 exec-in "in" "" ""
    endpin
    pin 3393 data-in "value" "i32" ""
    endpin
  endnode
  edge 3385 3392
  edge 3386 3389
  edge 3390 3393
endgraph
