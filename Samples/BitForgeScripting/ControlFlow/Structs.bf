bitforge-source 4
asset 5200 library "Struct values"
member 5290 struct "Item" "" ""
  meta "10" "Label:string"
  meta "2" "Count:i32"
  meta "27" "State:enum:4890"
endmember
member 5292 struct "InventorySlot" "" ""
  meta "1" "Item:struct:5290"
endmember
member 5294 struct "ObjectLink" "" ""
  meta "1" "Target:strong_object"
endmember
graph 5201 function "Make item"
  node 5202 "entry"
    pin 5203 exec-out "then" "" ""
    endpin
    pin 5204 data-out "count" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 5205 "make_struct"
    pin 5206 data-in "field_2" "i32" ""
    endpin
    pin 5207 data-in "field_10" "string" "Café"
    endpin
    pin 5208 data-in "field_27" "enum:4890" "18446744073709551615"
    endpin
    pin 5209 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5210 "return"
    pin 5211 exec-in "in" "" ""
    endpin
    pin 5212 data-in "value" "struct:5290" ""
    endpin
  endnode
  edge 5203 5211
  edge 5204 5206
  edge 5209 5212
endgraph
graph 5221 function "Read item count"
  node 5222 "entry"
    pin 5223 exec-out "then" "" ""
    endpin
    pin 5224 data-out "item" "struct:5290" ""
      meta "index" "0"
    endpin
  endnode
  node 5225 "struct_get"
    meta "field" "2"
    pin 5226 data-in "input" "struct:5290" ""
    endpin
    pin 5227 data-out "value" "i32" ""
    endpin
  endnode
  node 5228 "return"
    pin 5229 exec-in "in" "" ""
    endpin
    pin 5230 data-in "value" "i32" ""
    endpin
  endnode
  edge 5223 5229
  edge 5224 5226
  edge 5227 5230
endgraph
graph 5241 function "Read item label"
  node 5242 "entry"
    pin 5243 exec-out "then" "" ""
    endpin
    pin 5244 data-out "item" "struct:5290" ""
      meta "index" "0"
    endpin
  endnode
  node 5245 "struct_get"
    meta "field" "10"
    pin 5246 data-in "input" "struct:5290" ""
    endpin
    pin 5247 data-out "value" "string" ""
    endpin
  endnode
  node 5248 "return"
    pin 5249 exec-in "in" "" ""
    endpin
    pin 5250 data-in "value" "string" ""
    endpin
  endnode
  edge 5243 5249
  edge 5244 5246
  edge 5247 5250
endgraph
graph 5301 function "Copy item then replace original"
  node 5302 "entry"
    pin 5303 exec-out "then" "" ""
    endpin
    pin 5304 data-out "count" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 5305 "local"
    pin 5306 data-in "initial" "struct:5290" ""
    endpin
    pin 5307 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5308 "local"
    pin 5309 data-in "initial" "struct:5290" ""
    endpin
    pin 5310 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5311 "local"
    pin 5312 data-in "initial" "i32" "0"
    endpin
    pin 5313 data-out "value" "i32" ""
    endpin
  endnode
  node 5314 "call"
    meta "graph" "5201"
    meta "result" "5305"
    pin 5315 exec-in "in" "" ""
    endpin
    pin 5316 exec-out "then" "" ""
    endpin
    pin 5317 data-in "arg0" "i32" ""
    endpin
  endnode
  node 5318 "store"
    meta "local" "5308"
    pin 5319 exec-in "in" "" ""
    endpin
    pin 5320 exec-out "then" "" ""
    endpin
    pin 5321 data-in "value" "struct:5290" ""
    endpin
  endnode
  node 5322 "call"
    meta "graph" "5201"
    meta "result" "5305"
    pin 5323 exec-in "in" "" ""
    endpin
    pin 5324 exec-out "then" "" ""
    endpin
    pin 5325 data-in "arg0" "i32" "99"
    endpin
  endnode
  node 5326 "call"
    meta "graph" "5221"
    meta "result" "5311"
    pin 5327 exec-in "in" "" ""
    endpin
    pin 5328 exec-out "then" "" ""
    endpin
    pin 5329 data-in "arg0" "struct:5290" ""
    endpin
  endnode
  node 5330 "return"
    pin 5331 exec-in "in" "" ""
    endpin
    pin 5332 data-in "value" "i32" ""
    endpin
  endnode
  edge 5303 5315
  edge 5304 5317
  edge 5307 5321
  edge 5310 5329
  edge 5313 5332
  edge 5316 5319
  edge 5320 5323
  edge 5324 5327
  edge 5328 5331
endgraph
graph 5351 function "Default item"
  node 5352 "entry"
    pin 5353 exec-out "then" "" ""
    endpin
  endnode
  node 5354 "local"
    pin 5355 data-in "initial" "struct:5290" ""
    endpin
    pin 5356 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5357 "return"
    pin 5358 exec-in "in" "" ""
    endpin
    pin 5359 data-in "value" "struct:5290" ""
    endpin
  endnode
  edge 5353 5358
  edge 5356 5359
endgraph
graph 5361 function "Replace item label"
  node 5362 "entry"
    pin 5363 exec-out "then" "" ""
    endpin
    pin 5364 data-out "item" "struct:5290" ""
      meta "index" "0"
    endpin
    pin 5365 data-out "label" "string" ""
      meta "index" "1"
    endpin
  endnode
  node 5366 "struct_with"
    meta "field" "10"
    pin 5367 data-in "input" "struct:5290" ""
    endpin
    pin 5368 data-in "replacement" "string" ""
    endpin
    pin 5369 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5370 "return"
    pin 5371 exec-in "in" "" ""
    endpin
    pin 5372 data-in "value" "struct:5290" ""
    endpin
  endnode
  edge 5363 5371
  edge 5364 5367
  edge 5365 5368
  edge 5369 5372
endgraph
graph 5381 function "Read the replacement count"
  node 5382 "entry"
    pin 5383 exec-out "then" "" ""
    endpin
  endnode
  node 5384 "local"
    pin 5385 data-in "initial" "struct:5290" ""
    endpin
    pin 5386 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5387 "struct_with"
    meta "field" "2"
    pin 5388 data-in "input" "struct:5290" ""
    endpin
    pin 5389 data-in "replacement" "i32" "57"
    endpin
    pin 5390 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5391 "struct_get"
    meta "field" "2"
    pin 5392 data-in "input" "struct:5290" ""
    endpin
    pin 5393 data-out "value" "i32" ""
    endpin
  endnode
  node 5394 "return"
    pin 5395 exec-in "in" "" ""
    endpin
    pin 5396 data-in "value" "i32" ""
    endpin
  endnode
  edge 5383 5395
  edge 5386 5388
  edge 5390 5392
  edge 5393 5396
endgraph
graph 5501 function "Read slot count"
  node 5502 "entry"
    pin 5503 exec-out "then" "" ""
    endpin
    pin 5504 data-out "slot" "struct:5292" ""
      meta "index" "0"
    endpin
  endnode
  node 5505 "struct_get"
    meta "field" "1"
    pin 5506 data-in "input" "struct:5292" ""
    endpin
    pin 5507 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5508 "struct_get"
    meta "field" "2"
    pin 5509 data-in "input" "struct:5290" ""
    endpin
    pin 5510 data-out "value" "i32" ""
    endpin
  endnode
  node 5511 "return"
    pin 5512 exec-in "in" "" ""
    endpin
    pin 5513 data-in "value" "i32" ""
    endpin
  endnode
  edge 5503 5512
  edge 5504 5506
  edge 5507 5509
  edge 5510 5513
endgraph
graph 5514 function "Replace item in default slot"
  node 5515 "entry"
    pin 5516 exec-out "then" "" ""
    endpin
  endnode
  node 5517 "local"
    pin 5518 data-in "initial" "struct:5292" ""
    endpin
    pin 5519 data-out "value" "struct:5292" ""
    endpin
  endnode
  node 5520 "struct_get"
    meta "field" "1"
    pin 5521 data-in "input" "struct:5292" ""
    endpin
    pin 5522 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5523 "struct_with"
    meta "field" "2"
    pin 5524 data-in "input" "struct:5290" ""
    endpin
    pin 5525 data-in "replacement" "i32" "17"
    endpin
    pin 5526 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5527 "struct_with"
    meta "field" "1"
    pin 5528 data-in "input" "struct:5292" ""
    endpin
    pin 5529 data-in "replacement" "struct:5290" ""
    endpin
    pin 5530 data-out "value" "struct:5292" ""
    endpin
  endnode
  node 5531 "return"
    pin 5532 exec-in "in" "" ""
    endpin
    pin 5533 data-in "value" "struct:5292" ""
    endpin
  endnode
  edge 5516 5532
  edge 5519 5521
  edge 5519 5528
  edge 5522 5524
  edge 5526 5529
  edge 5530 5533
endgraph
graph 5534 function "Read updated slot"
  node 5535 "entry"
    pin 5536 exec-out "then" "" ""
    endpin
  endnode
  node 5537 "local"
    pin 5538 data-in "initial" "struct:5292" ""
    endpin
    pin 5539 data-out "value" "struct:5292" ""
    endpin
  endnode
  node 5540 "local"
    pin 5541 data-in "initial" "i32" "0"
    endpin
    pin 5542 data-out "value" "i32" ""
    endpin
  endnode
  node 5543 "call"
    meta "graph" "5514"
    meta "result" "5537"
    pin 5544 exec-in "in" "" ""
    endpin
    pin 5545 exec-out "then" "" ""
    endpin
  endnode
  node 5546 "call"
    meta "graph" "5501"
    meta "result" "5540"
    pin 5547 exec-in "in" "" ""
    endpin
    pin 5548 exec-out "then" "" ""
    endpin
    pin 5549 data-in "arg0" "struct:5292" ""
    endpin
  endnode
  node 5550 "return"
    pin 5551 exec-in "in" "" ""
    endpin
    pin 5552 data-in "value" "i32" ""
    endpin
  endnode
  node 5553 "struct_get"
    meta "field" "1"
    pin 5554 data-in "input" "struct:5292" ""
    endpin
    pin 5555 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5556 "make_struct"
    pin 5557 data-in "field_1" "struct:5290" ""
    endpin
    pin 5558 data-out "value" "struct:5292" ""
    endpin
  endnode
  edge 5536 5544
  edge 5539 5554
  edge 5542 5552
  edge 5545 5547
  edge 5548 5551
  edge 5555 5557
  edge 5558 5549
endgraph
graph 5570 function "Round-trip expanded inventory slot"
  node 5571 "entry"
    pin 5572 exec-out "then" "" ""
    endpin
    pin 5573 data-out "slot" "struct:5292" ""
      meta "index" "0"
    endpin
    pin 5574 data-out "Item" "struct:5290" ""
      meta "struct_field" "1"
      meta "struct_parent" "5573"
    endpin
    pin 5575 data-out "Count" "i32" ""
      meta "struct_field" "2"
      meta "struct_parent" "5574"
    endpin
    pin 5576 data-out "Label" "string" ""
      meta "struct_field" "10"
      meta "struct_parent" "5574"
    endpin
    pin 5577 data-out "State" "enum:4890" ""
      meta "struct_field" "27"
      meta "struct_parent" "5574"
    endpin
  endnode
  node 5578 "return"
    pin 5579 exec-in "in" "" ""
    endpin
    pin 5580 data-in "value" "struct:5292" ""
    endpin
    pin 5581 data-in "Item" "struct:5290" ""
      meta "struct_field" "1"
      meta "struct_parent" "5580"
    endpin
    pin 5582 data-in "Count" "i32" "0"
      meta "struct_field" "2"
      meta "struct_parent" "5581"
    endpin
    pin 5583 data-in "Label" "string" ""
      meta "struct_field" "10"
      meta "struct_parent" "5581"
    endpin
    pin 5584 data-in "State" "enum:4890" "18446744073709551615"
      meta "struct_field" "27"
      meta "struct_parent" "5581"
    endpin
  endnode
  edge 5572 5579
  edge 5575 5582
  edge 5576 5583
  edge 5577 5584
endgraph
graph 5590 function "Read strong object from struct"
  node 5591 "entry"
    pin 5592 exec-out "then" "" ""
    endpin
    pin 5593 data-out "link" "struct:5294" ""
      meta "index" "0"
    endpin
  endnode
  node 5594 "struct_get"
    meta "field" "1"
    pin 5595 data-in "input" "struct:5294" ""
    endpin
    pin 5596 data-out "value" "strong_object" ""
    endpin
  endnode
  node 5597 "return"
    pin 5598 exec-in "in" "" ""
    endpin
    pin 5599 data-in "value" "strong_object" ""
    endpin
  endnode
  edge 5592 5598
  edge 5593 5595
  edge 5596 5599
endgraph
graph 5600 function "Replace strong object in struct"
  node 5601 "entry"
    pin 5602 exec-out "then" "" ""
    endpin
    pin 5603 data-out "link" "struct:5294" ""
      meta "index" "0"
    endpin
    pin 5604 data-out "target" "strong_object" ""
      meta "index" "1"
    endpin
  endnode
  node 5605 "struct_with"
    meta "field" "1"
    pin 5606 data-in "input" "struct:5294" ""
    endpin
    pin 5607 data-in "replacement" "strong_object" ""
    endpin
    pin 5608 data-out "value" "struct:5294" ""
    endpin
  endnode
  node 5609 "return"
    pin 5610 exec-in "in" "" ""
    endpin
    pin 5611 data-in "value" "struct:5294" ""
    endpin
  endnode
  edge 5602 5610
  edge 5603 5606
  edge 5604 5607
  edge 5608 5611
endgraph
graph 5701 function "Parallel label"
  node 5702 "entry"
    pin 5703 exec-out "then" "" ""
    endpin
    pin 5704 data-out "index" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 5705 "return"
    pin 5706 exec-in "in" "" ""
    endpin
    pin 5707 data-in "value" "string" "Café"
    endpin
  endnode
  edge 5703 5706
endgraph
