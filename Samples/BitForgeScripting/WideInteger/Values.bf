bitforge-source 2
asset 2000 library "Wide integers"
graph 2001 function "i64 add"
  node 2002 "entry"
    pin 2003 exec-out "then" "" ""
    endpin
    pin 2004 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 2005 data-out "right" "i64" ""
      meta "index" "1"
    endpin
  endnode
  node 2006 "add"
    pin 2007 data-in "left" "i64" ""
    endpin
    pin 2008 data-in "right" "i64" ""
    endpin
    pin 2009 data-out "value" "i64" ""
    endpin
  endnode
  node 2010 "return"
    pin 2011 exec-in "in" "" ""
    endpin
    pin 2012 data-in "value" "i64" ""
    endpin
  endnode
  edge 2003 2011
  edge 2004 2007
  edge 2005 2008
  edge 2009 2012
endgraph
graph 2021 function "i64 subtract"
  node 2022 "entry"
    pin 2023 exec-out "then" "" ""
    endpin
    pin 2024 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 2025 data-out "right" "i64" ""
      meta "index" "1"
    endpin
  endnode
  node 2026 "subtract"
    pin 2027 data-in "left" "i64" ""
    endpin
    pin 2028 data-in "right" "i64" ""
    endpin
    pin 2029 data-out "value" "i64" ""
    endpin
  endnode
  node 2030 "return"
    pin 2031 exec-in "in" "" ""
    endpin
    pin 2032 data-in "value" "i64" ""
    endpin
  endnode
  edge 2023 2031
  edge 2024 2027
  edge 2025 2028
  edge 2029 2032
endgraph
graph 2041 function "i64 multiply"
  node 2042 "entry"
    pin 2043 exec-out "then" "" ""
    endpin
    pin 2044 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 2045 data-out "right" "i64" ""
      meta "index" "1"
    endpin
  endnode
  node 2046 "multiply"
    pin 2047 data-in "left" "i64" ""
    endpin
    pin 2048 data-in "right" "i64" ""
    endpin
    pin 2049 data-out "value" "i64" ""
    endpin
  endnode
  node 2050 "return"
    pin 2051 exec-in "in" "" ""
    endpin
    pin 2052 data-in "value" "i64" ""
    endpin
  endnode
  edge 2043 2051
  edge 2044 2047
  edge 2045 2048
  edge 2049 2052
endgraph
graph 2061 function "i64 divide"
  node 2062 "entry"
    pin 2063 exec-out "then" "" ""
    endpin
    pin 2064 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 2065 data-out "right" "i64" ""
      meta "index" "1"
    endpin
  endnode
  node 2066 "divide"
    pin 2067 data-in "left" "i64" ""
    endpin
    pin 2068 data-in "right" "i64" ""
    endpin
    pin 2069 data-out "value" "i64" ""
    endpin
  endnode
  node 2070 "return"
    pin 2071 exec-in "in" "" ""
    endpin
    pin 2072 data-in "value" "i64" ""
    endpin
  endnode
  edge 2063 2071
  edge 2064 2067
  edge 2065 2068
  edge 2069 2072
endgraph
graph 2081 function "i64 equal"
  node 2082 "entry"
    pin 2083 exec-out "then" "" ""
    endpin
    pin 2084 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 2085 data-out "right" "i64" ""
      meta "index" "1"
    endpin
  endnode
  node 2086 "equal"
    pin 2087 data-in "left" "i64" ""
    endpin
    pin 2088 data-in "right" "i64" ""
    endpin
    pin 2089 data-out "value" "bool" ""
    endpin
  endnode
  node 2090 "return"
    pin 2091 exec-in "in" "" ""
    endpin
    pin 2092 data-in "value" "bool" ""
    endpin
  endnode
  edge 2083 2091
  edge 2084 2087
  edge 2085 2088
  edge 2089 2092
endgraph
graph 2101 function "i64 less"
  node 2102 "entry"
    pin 2103 exec-out "then" "" ""
    endpin
    pin 2104 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 2105 data-out "right" "i64" ""
      meta "index" "1"
    endpin
  endnode
  node 2106 "less"
    pin 2107 data-in "left" "i64" ""
    endpin
    pin 2108 data-in "right" "i64" ""
    endpin
    pin 2109 data-out "value" "bool" ""
    endpin
  endnode
  node 2110 "return"
    pin 2111 exec-in "in" "" ""
    endpin
    pin 2112 data-in "value" "bool" ""
    endpin
  endnode
  edge 2103 2111
  edge 2104 2107
  edge 2105 2108
  edge 2109 2112
endgraph
graph 2201 function "u64 add"
  node 2202 "entry"
    pin 2203 exec-out "then" "" ""
    endpin
    pin 2204 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 2205 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 2206 "add"
    pin 2207 data-in "left" "u64" ""
    endpin
    pin 2208 data-in "right" "u64" ""
    endpin
    pin 2209 data-out "value" "u64" ""
    endpin
  endnode
  node 2210 "return"
    pin 2211 exec-in "in" "" ""
    endpin
    pin 2212 data-in "value" "u64" ""
    endpin
  endnode
  edge 2203 2211
  edge 2204 2207
  edge 2205 2208
  edge 2209 2212
endgraph
graph 2221 function "u64 subtract"
  node 2222 "entry"
    pin 2223 exec-out "then" "" ""
    endpin
    pin 2224 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 2225 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 2226 "subtract"
    pin 2227 data-in "left" "u64" ""
    endpin
    pin 2228 data-in "right" "u64" ""
    endpin
    pin 2229 data-out "value" "u64" ""
    endpin
  endnode
  node 2230 "return"
    pin 2231 exec-in "in" "" ""
    endpin
    pin 2232 data-in "value" "u64" ""
    endpin
  endnode
  edge 2223 2231
  edge 2224 2227
  edge 2225 2228
  edge 2229 2232
endgraph
graph 2241 function "u64 multiply"
  node 2242 "entry"
    pin 2243 exec-out "then" "" ""
    endpin
    pin 2244 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 2245 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 2246 "multiply"
    pin 2247 data-in "left" "u64" ""
    endpin
    pin 2248 data-in "right" "u64" ""
    endpin
    pin 2249 data-out "value" "u64" ""
    endpin
  endnode
  node 2250 "return"
    pin 2251 exec-in "in" "" ""
    endpin
    pin 2252 data-in "value" "u64" ""
    endpin
  endnode
  edge 2243 2251
  edge 2244 2247
  edge 2245 2248
  edge 2249 2252
endgraph
graph 2261 function "u64 divide"
  node 2262 "entry"
    pin 2263 exec-out "then" "" ""
    endpin
    pin 2264 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 2265 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 2266 "divide"
    pin 2267 data-in "left" "u64" ""
    endpin
    pin 2268 data-in "right" "u64" ""
    endpin
    pin 2269 data-out "value" "u64" ""
    endpin
  endnode
  node 2270 "return"
    pin 2271 exec-in "in" "" ""
    endpin
    pin 2272 data-in "value" "u64" ""
    endpin
  endnode
  edge 2263 2271
  edge 2264 2267
  edge 2265 2268
  edge 2269 2272
endgraph
graph 2281 function "u64 equal"
  node 2282 "entry"
    pin 2283 exec-out "then" "" ""
    endpin
    pin 2284 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 2285 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 2286 "equal"
    pin 2287 data-in "left" "u64" ""
    endpin
    pin 2288 data-in "right" "u64" ""
    endpin
    pin 2289 data-out "value" "bool" ""
    endpin
  endnode
  node 2290 "return"
    pin 2291 exec-in "in" "" ""
    endpin
    pin 2292 data-in "value" "bool" ""
    endpin
  endnode
  edge 2283 2291
  edge 2284 2287
  edge 2285 2288
  edge 2289 2292
endgraph
graph 2301 function "u64 less"
  node 2302 "entry"
    pin 2303 exec-out "then" "" ""
    endpin
    pin 2304 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 2305 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 2306 "less"
    pin 2307 data-in "left" "u64" ""
    endpin
    pin 2308 data-in "right" "u64" ""
    endpin
    pin 2309 data-out "value" "bool" ""
    endpin
  endnode
  node 2310 "return"
    pin 2311 exec-in "in" "" ""
    endpin
    pin 2312 data-in "value" "bool" ""
    endpin
  endnode
  edge 2303 2311
  edge 2304 2307
  edge 2305 2308
  edge 2309 2312
endgraph
graph 2321 function "Call unsigned add"
  node 2322 "entry"
    pin 2323 exec-out "then" "" ""
    endpin
    pin 2324 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 2325 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 2326 "local"
    pin 2327 data-in "initial" "u64" "0"
    endpin
    pin 2328 data-out "value" "u64" ""
    endpin
  endnode
  node 2329 "call"
    meta "graph" "2201"
    meta "result" "2326"
    pin 2330 exec-in "in" "" ""
    endpin
    pin 2331 data-in "arg0" "u64" ""
    endpin
    pin 2332 data-in "arg1" "u64" ""
    endpin
    pin 2333 exec-out "then" "" ""
    endpin
  endnode
  node 2334 "return"
    pin 2335 exec-in "in" "" ""
    endpin
    pin 2336 data-in "value" "u64" ""
    endpin
  endnode
  edge 2323 2330
  edge 2324 2331
  edge 2325 2332
  edge 2328 2336
  edge 2333 2335
endgraph
graph 2341 function "u64 to i64"
  node 2342 "entry"
    pin 2343 exec-out "then" "" ""
    endpin
    pin 2344 data-out "left" "u64" ""
      meta "index" "0"
    endpin
  endnode
  node 2346 "convert"
    pin 2347 data-in "input" "u64" ""
    endpin
    pin 2349 data-out "value" "i64" ""
    endpin
  endnode
  node 2350 "return"
    pin 2351 exec-in "in" "" ""
    endpin
    pin 2352 data-in "value" "i64" ""
    endpin
  endnode
  edge 2343 2351
  edge 2344 2347
  edge 2349 2352
endgraph
graph 2361 function "i64 to u64"
  node 2362 "entry"
    pin 2363 exec-out "then" "" ""
    endpin
    pin 2364 data-out "left" "i64" ""
      meta "index" "0"
    endpin
  endnode
  node 2366 "convert"
    pin 2367 data-in "input" "i64" ""
    endpin
    pin 2369 data-out "value" "u64" ""
    endpin
  endnode
  node 2370 "return"
    pin 2371 exec-in "in" "" ""
    endpin
    pin 2372 data-in "value" "u64" ""
    endpin
  endnode
  edge 2363 2371
  edge 2364 2367
  edge 2369 2372
endgraph
graph 2381 function "u64 to f64"
  node 2382 "entry"
    pin 2383 exec-out "then" "" ""
    endpin
    pin 2384 data-out "left" "u64" ""
      meta "index" "0"
    endpin
  endnode
  node 2386 "convert"
    pin 2387 data-in "input" "u64" ""
    endpin
    pin 2389 data-out "value" "f64" ""
    endpin
  endnode
  node 2390 "return"
    pin 2391 exec-in "in" "" ""
    endpin
    pin 2392 data-in "value" "f64" ""
    endpin
  endnode
  edge 2383 2391
  edge 2384 2387
  edge 2389 2392
endgraph
graph 2401 function "f64 to u64"
  node 2402 "entry"
    pin 2403 exec-out "then" "" ""
    endpin
    pin 2404 data-out "left" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 2406 "convert"
    pin 2407 data-in "input" "f64" ""
    endpin
    pin 2409 data-out "value" "u64" ""
    endpin
  endnode
  node 2410 "return"
    pin 2411 exec-in "in" "" ""
    endpin
    pin 2412 data-in "value" "u64" ""
    endpin
  endnode
  edge 2403 2411
  edge 2404 2407
  edge 2409 2412
endgraph
graph 2421 function "f64 to i64"
  node 2422 "entry"
    pin 2423 exec-out "then" "" ""
    endpin
    pin 2424 data-out "left" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 2426 "convert"
    pin 2427 data-in "input" "f64" ""
    endpin
    pin 2429 data-out "value" "i64" ""
    endpin
  endnode
  node 2430 "return"
    pin 2431 exec-in "in" "" ""
    endpin
    pin 2432 data-in "value" "i64" ""
    endpin
  endnode
  edge 2423 2431
  edge 2424 2427
  edge 2429 2432
endgraph
graph 2441 function "i64 to f32"
  node 2442 "entry"
    pin 2443 exec-out "then" "" ""
    endpin
    pin 2444 data-out "left" "i64" ""
      meta "index" "0"
    endpin
  endnode
  node 2446 "convert"
    pin 2447 data-in "input" "i64" ""
    endpin
    pin 2449 data-out "value" "f32" ""
    endpin
  endnode
  node 2450 "return"
    pin 2451 exec-in "in" "" ""
    endpin
    pin 2452 data-in "value" "f32" ""
    endpin
  endnode
  edge 2443 2451
  edge 2444 2447
  edge 2449 2452
endgraph
graph 2461 function "Minimum i64"
  node 2462 "entry"
    pin 2463 exec-out "then" "" ""
    endpin
  endnode
  node 2464 "return"
    pin 2465 exec-in "in" "" ""
    endpin
    pin 2466 data-in "value" "i64" "-9223372036854775808"
    endpin
  endnode
  edge 2463 2465
endgraph
