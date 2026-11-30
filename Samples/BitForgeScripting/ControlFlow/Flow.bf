bitforge-source 2
asset 200 library "Control Flow"
graph 201 function "SumTo"
  node 202 "entry"
    pin 203 exec-out "then" "" ""
    endpin
    pin 204 data-out "limit" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 205 "local"
    pin 206 data-in "initial" "i32" "0"
    endpin
    pin 207 data-out "value" "i32" ""
    endpin
  endnode
  node 208 "local"
    pin 209 data-in "initial" "i32" "0"
    endpin
    pin 210 data-out "value" "i32" ""
    endpin
  endnode
  node 211 "branch"
    pin 212 exec-in "in" "" ""
    endpin
    pin 213 data-in "condition" "bool" ""
    endpin
    pin 214 exec-out "true" "" ""
    endpin
    pin 215 exec-out "false" "" ""
    endpin
  endnode
  node 216 "less"
    pin 217 data-in "left" "i32" ""
    endpin
    pin 218 data-in "right" "i32" ""
    endpin
    pin 219 data-out "value" "bool" ""
    endpin
  endnode
  node 220 "add"
    pin 221 data-in "left" "i32" ""
    endpin
    pin 222 data-in "right" "i32" ""
    endpin
    pin 223 data-out "value" "i32" ""
    endpin
  endnode
  node 224 "add"
    pin 225 data-in "left" "i32" ""
    endpin
    pin 226 data-in "right" "i32" "1"
    endpin
    pin 227 data-out "value" "i32" ""
    endpin
  endnode
  node 228 "store"
    meta "local" "208"
    pin 229 exec-in "in" "" ""
    endpin
    pin 230 data-in "value" "i32" ""
    endpin
    pin 231 exec-out "then" "" ""
    endpin
  endnode
  node 232 "store"
    meta "local" "205"
    pin 233 exec-in "in" "" ""
    endpin
    pin 234 data-in "value" "i32" ""
    endpin
    pin 235 exec-out "then" "" ""
    endpin
  endnode
  node 236 "return"
    pin 237 exec-in "in" "" ""
    endpin
    pin 238 data-in "value" "i32" ""
    endpin
  endnode
  edge 203 212
  edge 204 218
  edge 207 217
  edge 207 222
  edge 207 225
  edge 210 221
  edge 210 238
  edge 214 229
  edge 215 237
  edge 219 213
  edge 223 230
  edge 227 234
  edge 231 233
  edge 235 212
endgraph
graph 240 function "Factorial"
  node 241 "entry"
    pin 242 exec-out "then" "" ""
    endpin
    pin 243 data-out "n" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 244 "branch"
    pin 245 exec-in "in" "" ""
    endpin
    pin 246 data-in "condition" "bool" ""
    endpin
    pin 247 exec-out "true" "" ""
    endpin
    pin 248 exec-out "false" "" ""
    endpin
  endnode
  node 249 "less"
    pin 250 data-in "left" "i32" ""
    endpin
    pin 251 data-in "right" "i32" "2"
    endpin
    pin 252 data-out "value" "bool" ""
    endpin
  endnode
  node 253 "return"
    pin 254 exec-in "in" "" ""
    endpin
    pin 255 data-in "value" "i32" "1"
    endpin
  endnode
  node 256 "local"
    pin 257 data-in "initial" "i32" "0"
    endpin
    pin 258 data-out "value" "i32" ""
    endpin
  endnode
  node 259 "subtract"
    pin 260 data-in "left" "i32" ""
    endpin
    pin 261 data-in "right" "i32" "1"
    endpin
    pin 262 data-out "value" "i32" ""
    endpin
  endnode
  node 263 "call"
    meta "graph" "240"
    meta "result" "256"
    pin 264 exec-in "in" "" ""
    endpin
    pin 265 data-in "arg0" "i32" ""
    endpin
    pin 266 exec-out "then" "" ""
    endpin
  endnode
  node 267 "multiply"
    pin 268 data-in "left" "i32" ""
    endpin
    pin 269 data-in "right" "i32" ""
    endpin
    pin 270 data-out "value" "i32" ""
    endpin
  endnode
  node 271 "return"
    pin 272 exec-in "in" "" ""
    endpin
    pin 273 data-in "value" "i32" ""
    endpin
  endnode
  edge 242 245
  edge 243 250
  edge 243 260
  edge 243 268
  edge 247 254
  edge 248 264
  edge 252 246
  edge 258 269
  edge 262 265
  edge 266 272
  edge 270 273
endgraph
