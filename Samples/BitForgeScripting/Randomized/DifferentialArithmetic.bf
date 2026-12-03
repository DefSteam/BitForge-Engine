bitforge-source 2
asset 8100000 library "Seeded randomized differential graphs"
graph 8100001 function "Randomized arithmetic 00"
  node 8300010 "entry"
    pin 8200001 exec-out "then" "" ""
    endpin
    pin 8200002 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8300011 "multiply"
    pin 8200003 data-in "left" "i32" ""
    endpin
    pin 8200004 data-in "right" "i32" "-1"
    endpin
    pin 8200005 data-out "value" "i32" ""
    endpin
  endnode
  node 8300012 "add"
    pin 8200006 data-in "left" "i32" ""
    endpin
    pin 8200007 data-in "right" "i32" "3"
    endpin
    pin 8200008 data-out "value" "i32" ""
    endpin
  endnode
  node 8300013 "multiply"
    pin 8200009 data-in "left" "i32" ""
    endpin
    pin 8200010 data-in "right" "i32" "2"
    endpin
    pin 8200011 data-out "value" "i32" ""
    endpin
  endnode
  node 8300014 "multiply"
    pin 8200012 data-in "left" "i32" ""
    endpin
    pin 8200013 data-in "right" "i32" "2"
    endpin
    pin 8200014 data-out "value" "i32" ""
    endpin
  endnode
  node 8300015 "subtract"
    pin 8200015 data-in "left" "i32" ""
    endpin
    pin 8200016 data-in "right" "i32" "1"
    endpin
    pin 8200017 data-out "value" "i32" ""
    endpin
  endnode
  node 8300016 "subtract"
    pin 8200018 data-in "left" "i32" ""
    endpin
    pin 8200019 data-in "right" "i32" "3"
    endpin
    pin 8200020 data-out "value" "i32" ""
    endpin
  endnode
  node 8300017 "subtract"
    pin 8200021 data-in "left" "i32" ""
    endpin
    pin 8200022 data-in "right" "i32" "4"
    endpin
    pin 8200023 data-out "value" "i32" ""
    endpin
  endnode
  node 8300018 "add"
    pin 8200024 data-in "left" "i32" ""
    endpin
    pin 8200025 data-in "right" "i32" "0"
    endpin
    pin 8200026 data-out "value" "i32" ""
    endpin
  endnode
  node 8300019 "multiply"
    pin 8200027 data-in "left" "i32" ""
    endpin
    pin 8200028 data-in "right" "i32" "-1"
    endpin
    pin 8200029 data-out "value" "i32" ""
    endpin
  endnode
  node 8300020 "add"
    pin 8200030 data-in "left" "i32" ""
    endpin
    pin 8200031 data-in "right" "i32" "-1"
    endpin
    pin 8200032 data-out "value" "i32" ""
    endpin
  endnode
  node 8300021 "subtract"
    pin 8200033 data-in "left" "i32" ""
    endpin
    pin 8200034 data-in "right" "i32" "3"
    endpin
    pin 8200035 data-out "value" "i32" ""
    endpin
  endnode
  node 8300022 "return"
    pin 8200036 exec-in "in" "" ""
    endpin
    pin 8200037 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200001 8200036
  edge 8200002 8200003
  edge 8200005 8200006
  edge 8200008 8200009
  edge 8200011 8200012
  edge 8200014 8200015
  edge 8200017 8200018
  edge 8200020 8200021
  edge 8200023 8200024
  edge 8200026 8200027
  edge 8200029 8200030
  edge 8200032 8200033
  edge 8200035 8200037
endgraph
graph 8100002 function "Randomized arithmetic 01"
  node 8301010 "entry"
    pin 8200038 exec-out "then" "" ""
    endpin
    pin 8200039 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8301011 "add"
    pin 8200040 data-in "left" "i32" ""
    endpin
    pin 8200041 data-in "right" "i32" "1"
    endpin
    pin 8200042 data-out "value" "i32" ""
    endpin
  endnode
  node 8301012 "multiply"
    pin 8200043 data-in "left" "i32" ""
    endpin
    pin 8200044 data-in "right" "i32" "0"
    endpin
    pin 8200045 data-out "value" "i32" ""
    endpin
  endnode
  node 8301013 "subtract"
    pin 8200046 data-in "left" "i32" ""
    endpin
    pin 8200047 data-in "right" "i32" "4"
    endpin
    pin 8200048 data-out "value" "i32" ""
    endpin
  endnode
  node 8301014 "multiply"
    pin 8200049 data-in "left" "i32" ""
    endpin
    pin 8200050 data-in "right" "i32" "-2"
    endpin
    pin 8200051 data-out "value" "i32" ""
    endpin
  endnode
  node 8301015 "multiply"
    pin 8200052 data-in "left" "i32" ""
    endpin
    pin 8200053 data-in "right" "i32" "0"
    endpin
    pin 8200054 data-out "value" "i32" ""
    endpin
  endnode
  node 8301016 "subtract"
    pin 8200055 data-in "left" "i32" ""
    endpin
    pin 8200056 data-in "right" "i32" "-3"
    endpin
    pin 8200057 data-out "value" "i32" ""
    endpin
  endnode
  node 8301017 "subtract"
    pin 8200058 data-in "left" "i32" ""
    endpin
    pin 8200059 data-in "right" "i32" "0"
    endpin
    pin 8200060 data-out "value" "i32" ""
    endpin
  endnode
  node 8301018 "subtract"
    pin 8200061 data-in "left" "i32" ""
    endpin
    pin 8200062 data-in "right" "i32" "1"
    endpin
    pin 8200063 data-out "value" "i32" ""
    endpin
  endnode
  node 8301019 "add"
    pin 8200064 data-in "left" "i32" ""
    endpin
    pin 8200065 data-in "right" "i32" "2"
    endpin
    pin 8200066 data-out "value" "i32" ""
    endpin
  endnode
  node 8301020 "add"
    pin 8200067 data-in "left" "i32" ""
    endpin
    pin 8200068 data-in "right" "i32" "-3"
    endpin
    pin 8200069 data-out "value" "i32" ""
    endpin
  endnode
  node 8301021 "return"
    pin 8200070 exec-in "in" "" ""
    endpin
    pin 8200071 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200038 8200070
  edge 8200039 8200040
  edge 8200042 8200043
  edge 8200045 8200046
  edge 8200048 8200049
  edge 8200051 8200052
  edge 8200054 8200055
  edge 8200057 8200058
  edge 8200060 8200061
  edge 8200063 8200064
  edge 8200066 8200067
  edge 8200069 8200071
endgraph
graph 8100003 function "Randomized arithmetic 02"
  node 8302010 "entry"
    pin 8200072 exec-out "then" "" ""
    endpin
    pin 8200073 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8302011 "subtract"
    pin 8200074 data-in "left" "i32" ""
    endpin
    pin 8200075 data-in "right" "i32" "-3"
    endpin
    pin 8200076 data-out "value" "i32" ""
    endpin
  endnode
  node 8302012 "multiply"
    pin 8200077 data-in "left" "i32" ""
    endpin
    pin 8200078 data-in "right" "i32" "2"
    endpin
    pin 8200079 data-out "value" "i32" ""
    endpin
  endnode
  node 8302013 "subtract"
    pin 8200080 data-in "left" "i32" ""
    endpin
    pin 8200081 data-in "right" "i32" "2"
    endpin
    pin 8200082 data-out "value" "i32" ""
    endpin
  endnode
  node 8302014 "add"
    pin 8200083 data-in "left" "i32" ""
    endpin
    pin 8200084 data-in "right" "i32" "-1"
    endpin
    pin 8200085 data-out "value" "i32" ""
    endpin
  endnode
  node 8302015 "multiply"
    pin 8200086 data-in "left" "i32" ""
    endpin
    pin 8200087 data-in "right" "i32" "1"
    endpin
    pin 8200088 data-out "value" "i32" ""
    endpin
  endnode
  node 8302016 "add"
    pin 8200089 data-in "left" "i32" ""
    endpin
    pin 8200090 data-in "right" "i32" "-1"
    endpin
    pin 8200091 data-out "value" "i32" ""
    endpin
  endnode
  node 8302017 "return"
    pin 8200092 exec-in "in" "" ""
    endpin
    pin 8200093 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200072 8200092
  edge 8200073 8200074
  edge 8200076 8200077
  edge 8200079 8200080
  edge 8200082 8200083
  edge 8200085 8200086
  edge 8200088 8200089
  edge 8200091 8200093
endgraph
graph 8100004 function "Randomized arithmetic 03"
  node 8303010 "entry"
    pin 8200094 exec-out "then" "" ""
    endpin
    pin 8200095 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8303011 "multiply"
    pin 8200096 data-in "left" "i32" ""
    endpin
    pin 8200097 data-in "right" "i32" "0"
    endpin
    pin 8200098 data-out "value" "i32" ""
    endpin
  endnode
  node 8303012 "subtract"
    pin 8200099 data-in "left" "i32" ""
    endpin
    pin 8200100 data-in "right" "i32" "2"
    endpin
    pin 8200101 data-out "value" "i32" ""
    endpin
  endnode
  node 8303013 "subtract"
    pin 8200102 data-in "left" "i32" ""
    endpin
    pin 8200103 data-in "right" "i32" "1"
    endpin
    pin 8200104 data-out "value" "i32" ""
    endpin
  endnode
  node 8303014 "subtract"
    pin 8200105 data-in "left" "i32" ""
    endpin
    pin 8200106 data-in "right" "i32" "-1"
    endpin
    pin 8200107 data-out "value" "i32" ""
    endpin
  endnode
  node 8303015 "add"
    pin 8200108 data-in "left" "i32" ""
    endpin
    pin 8200109 data-in "right" "i32" "0"
    endpin
    pin 8200110 data-out "value" "i32" ""
    endpin
  endnode
  node 8303016 "multiply"
    pin 8200111 data-in "left" "i32" ""
    endpin
    pin 8200112 data-in "right" "i32" "1"
    endpin
    pin 8200113 data-out "value" "i32" ""
    endpin
  endnode
  node 8303017 "multiply"
    pin 8200114 data-in "left" "i32" ""
    endpin
    pin 8200115 data-in "right" "i32" "-1"
    endpin
    pin 8200116 data-out "value" "i32" ""
    endpin
  endnode
  node 8303018 "subtract"
    pin 8200117 data-in "left" "i32" ""
    endpin
    pin 8200118 data-in "right" "i32" "0"
    endpin
    pin 8200119 data-out "value" "i32" ""
    endpin
  endnode
  node 8303019 "add"
    pin 8200120 data-in "left" "i32" ""
    endpin
    pin 8200121 data-in "right" "i32" "0"
    endpin
    pin 8200122 data-out "value" "i32" ""
    endpin
  endnode
  node 8303020 "return"
    pin 8200123 exec-in "in" "" ""
    endpin
    pin 8200124 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200094 8200123
  edge 8200095 8200096
  edge 8200098 8200099
  edge 8200101 8200102
  edge 8200104 8200105
  edge 8200107 8200108
  edge 8200110 8200111
  edge 8200113 8200114
  edge 8200116 8200117
  edge 8200119 8200120
  edge 8200122 8200124
endgraph
graph 8100005 function "Randomized arithmetic 04"
  node 8304010 "entry"
    pin 8200125 exec-out "then" "" ""
    endpin
    pin 8200126 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8304011 "subtract"
    pin 8200127 data-in "left" "i32" ""
    endpin
    pin 8200128 data-in "right" "i32" "3"
    endpin
    pin 8200129 data-out "value" "i32" ""
    endpin
  endnode
  node 8304012 "subtract"
    pin 8200130 data-in "left" "i32" ""
    endpin
    pin 8200131 data-in "right" "i32" "-4"
    endpin
    pin 8200132 data-out "value" "i32" ""
    endpin
  endnode
  node 8304013 "subtract"
    pin 8200133 data-in "left" "i32" ""
    endpin
    pin 8200134 data-in "right" "i32" "-1"
    endpin
    pin 8200135 data-out "value" "i32" ""
    endpin
  endnode
  node 8304014 "multiply"
    pin 8200136 data-in "left" "i32" ""
    endpin
    pin 8200137 data-in "right" "i32" "2"
    endpin
    pin 8200138 data-out "value" "i32" ""
    endpin
  endnode
  node 8304015 "multiply"
    pin 8200139 data-in "left" "i32" ""
    endpin
    pin 8200140 data-in "right" "i32" "2"
    endpin
    pin 8200141 data-out "value" "i32" ""
    endpin
  endnode
  node 8304016 "return"
    pin 8200142 exec-in "in" "" ""
    endpin
    pin 8200143 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200125 8200142
  edge 8200126 8200127
  edge 8200129 8200130
  edge 8200132 8200133
  edge 8200135 8200136
  edge 8200138 8200139
  edge 8200141 8200143
endgraph
graph 8100006 function "Randomized arithmetic 05"
  node 8305010 "entry"
    pin 8200144 exec-out "then" "" ""
    endpin
    pin 8200145 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8305011 "add"
    pin 8200146 data-in "left" "i32" ""
    endpin
    pin 8200147 data-in "right" "i32" "2"
    endpin
    pin 8200148 data-out "value" "i32" ""
    endpin
  endnode
  node 8305012 "add"
    pin 8200149 data-in "left" "i32" ""
    endpin
    pin 8200150 data-in "right" "i32" "1"
    endpin
    pin 8200151 data-out "value" "i32" ""
    endpin
  endnode
  node 8305013 "multiply"
    pin 8200152 data-in "left" "i32" ""
    endpin
    pin 8200153 data-in "right" "i32" "-2"
    endpin
    pin 8200154 data-out "value" "i32" ""
    endpin
  endnode
  node 8305014 "multiply"
    pin 8200155 data-in "left" "i32" ""
    endpin
    pin 8200156 data-in "right" "i32" "2"
    endpin
    pin 8200157 data-out "value" "i32" ""
    endpin
  endnode
  node 8305015 "multiply"
    pin 8200158 data-in "left" "i32" ""
    endpin
    pin 8200159 data-in "right" "i32" "1"
    endpin
    pin 8200160 data-out "value" "i32" ""
    endpin
  endnode
  node 8305016 "subtract"
    pin 8200161 data-in "left" "i32" ""
    endpin
    pin 8200162 data-in "right" "i32" "3"
    endpin
    pin 8200163 data-out "value" "i32" ""
    endpin
  endnode
  node 8305017 "multiply"
    pin 8200164 data-in "left" "i32" ""
    endpin
    pin 8200165 data-in "right" "i32" "-1"
    endpin
    pin 8200166 data-out "value" "i32" ""
    endpin
  endnode
  node 8305018 "multiply"
    pin 8200167 data-in "left" "i32" ""
    endpin
    pin 8200168 data-in "right" "i32" "2"
    endpin
    pin 8200169 data-out "value" "i32" ""
    endpin
  endnode
  node 8305019 "subtract"
    pin 8200170 data-in "left" "i32" ""
    endpin
    pin 8200171 data-in "right" "i32" "3"
    endpin
    pin 8200172 data-out "value" "i32" ""
    endpin
  endnode
  node 8305020 "return"
    pin 8200173 exec-in "in" "" ""
    endpin
    pin 8200174 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200144 8200173
  edge 8200145 8200146
  edge 8200148 8200149
  edge 8200151 8200152
  edge 8200154 8200155
  edge 8200157 8200158
  edge 8200160 8200161
  edge 8200163 8200164
  edge 8200166 8200167
  edge 8200169 8200170
  edge 8200172 8200174
endgraph
graph 8100007 function "Randomized arithmetic 06"
  node 8306010 "entry"
    pin 8200175 exec-out "then" "" ""
    endpin
    pin 8200176 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8306011 "add"
    pin 8200177 data-in "left" "i32" ""
    endpin
    pin 8200178 data-in "right" "i32" "0"
    endpin
    pin 8200179 data-out "value" "i32" ""
    endpin
  endnode
  node 8306012 "multiply"
    pin 8200180 data-in "left" "i32" ""
    endpin
    pin 8200181 data-in "right" "i32" "-1"
    endpin
    pin 8200182 data-out "value" "i32" ""
    endpin
  endnode
  node 8306013 "subtract"
    pin 8200183 data-in "left" "i32" ""
    endpin
    pin 8200184 data-in "right" "i32" "-1"
    endpin
    pin 8200185 data-out "value" "i32" ""
    endpin
  endnode
  node 8306014 "subtract"
    pin 8200186 data-in "left" "i32" ""
    endpin
    pin 8200187 data-in "right" "i32" "-3"
    endpin
    pin 8200188 data-out "value" "i32" ""
    endpin
  endnode
  node 8306015 "return"
    pin 8200189 exec-in "in" "" ""
    endpin
    pin 8200190 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200175 8200189
  edge 8200176 8200177
  edge 8200179 8200180
  edge 8200182 8200183
  edge 8200185 8200186
  edge 8200188 8200190
endgraph
graph 8100008 function "Randomized arithmetic 07"
  node 8307010 "entry"
    pin 8200191 exec-out "then" "" ""
    endpin
    pin 8200192 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8307011 "multiply"
    pin 8200193 data-in "left" "i32" ""
    endpin
    pin 8200194 data-in "right" "i32" "1"
    endpin
    pin 8200195 data-out "value" "i32" ""
    endpin
  endnode
  node 8307012 "multiply"
    pin 8200196 data-in "left" "i32" ""
    endpin
    pin 8200197 data-in "right" "i32" "-2"
    endpin
    pin 8200198 data-out "value" "i32" ""
    endpin
  endnode
  node 8307013 "subtract"
    pin 8200199 data-in "left" "i32" ""
    endpin
    pin 8200200 data-in "right" "i32" "3"
    endpin
    pin 8200201 data-out "value" "i32" ""
    endpin
  endnode
  node 8307014 "multiply"
    pin 8200202 data-in "left" "i32" ""
    endpin
    pin 8200203 data-in "right" "i32" "-1"
    endpin
    pin 8200204 data-out "value" "i32" ""
    endpin
  endnode
  node 8307015 "subtract"
    pin 8200205 data-in "left" "i32" ""
    endpin
    pin 8200206 data-in "right" "i32" "-3"
    endpin
    pin 8200207 data-out "value" "i32" ""
    endpin
  endnode
  node 8307016 "multiply"
    pin 8200208 data-in "left" "i32" ""
    endpin
    pin 8200209 data-in "right" "i32" "-1"
    endpin
    pin 8200210 data-out "value" "i32" ""
    endpin
  endnode
  node 8307017 "subtract"
    pin 8200211 data-in "left" "i32" ""
    endpin
    pin 8200212 data-in "right" "i32" "-4"
    endpin
    pin 8200213 data-out "value" "i32" ""
    endpin
  endnode
  node 8307018 "add"
    pin 8200214 data-in "left" "i32" ""
    endpin
    pin 8200215 data-in "right" "i32" "-1"
    endpin
    pin 8200216 data-out "value" "i32" ""
    endpin
  endnode
  node 8307019 "add"
    pin 8200217 data-in "left" "i32" ""
    endpin
    pin 8200218 data-in "right" "i32" "4"
    endpin
    pin 8200219 data-out "value" "i32" ""
    endpin
  endnode
  node 8307020 "return"
    pin 8200220 exec-in "in" "" ""
    endpin
    pin 8200221 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200191 8200220
  edge 8200192 8200193
  edge 8200195 8200196
  edge 8200198 8200199
  edge 8200201 8200202
  edge 8200204 8200205
  edge 8200207 8200208
  edge 8200210 8200211
  edge 8200213 8200214
  edge 8200216 8200217
  edge 8200219 8200221
endgraph
graph 8100009 function "Randomized arithmetic 08"
  node 8308010 "entry"
    pin 8200222 exec-out "then" "" ""
    endpin
    pin 8200223 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8308011 "multiply"
    pin 8200224 data-in "left" "i32" ""
    endpin
    pin 8200225 data-in "right" "i32" "2"
    endpin
    pin 8200226 data-out "value" "i32" ""
    endpin
  endnode
  node 8308012 "multiply"
    pin 8200227 data-in "left" "i32" ""
    endpin
    pin 8200228 data-in "right" "i32" "-2"
    endpin
    pin 8200229 data-out "value" "i32" ""
    endpin
  endnode
  node 8308013 "add"
    pin 8200230 data-in "left" "i32" ""
    endpin
    pin 8200231 data-in "right" "i32" "-1"
    endpin
    pin 8200232 data-out "value" "i32" ""
    endpin
  endnode
  node 8308014 "subtract"
    pin 8200233 data-in "left" "i32" ""
    endpin
    pin 8200234 data-in "right" "i32" "1"
    endpin
    pin 8200235 data-out "value" "i32" ""
    endpin
  endnode
  node 8308015 "subtract"
    pin 8200236 data-in "left" "i32" ""
    endpin
    pin 8200237 data-in "right" "i32" "1"
    endpin
    pin 8200238 data-out "value" "i32" ""
    endpin
  endnode
  node 8308016 "return"
    pin 8200239 exec-in "in" "" ""
    endpin
    pin 8200240 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200222 8200239
  edge 8200223 8200224
  edge 8200226 8200227
  edge 8200229 8200230
  edge 8200232 8200233
  edge 8200235 8200236
  edge 8200238 8200240
endgraph
graph 8100010 function "Randomized arithmetic 09"
  node 8309010 "entry"
    pin 8200241 exec-out "then" "" ""
    endpin
    pin 8200242 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8309011 "add"
    pin 8200243 data-in "left" "i32" ""
    endpin
    pin 8200244 data-in "right" "i32" "2"
    endpin
    pin 8200245 data-out "value" "i32" ""
    endpin
  endnode
  node 8309012 "subtract"
    pin 8200246 data-in "left" "i32" ""
    endpin
    pin 8200247 data-in "right" "i32" "4"
    endpin
    pin 8200248 data-out "value" "i32" ""
    endpin
  endnode
  node 8309013 "add"
    pin 8200249 data-in "left" "i32" ""
    endpin
    pin 8200250 data-in "right" "i32" "4"
    endpin
    pin 8200251 data-out "value" "i32" ""
    endpin
  endnode
  node 8309014 "multiply"
    pin 8200252 data-in "left" "i32" ""
    endpin
    pin 8200253 data-in "right" "i32" "0"
    endpin
    pin 8200254 data-out "value" "i32" ""
    endpin
  endnode
  node 8309015 "subtract"
    pin 8200255 data-in "left" "i32" ""
    endpin
    pin 8200256 data-in "right" "i32" "-3"
    endpin
    pin 8200257 data-out "value" "i32" ""
    endpin
  endnode
  node 8309016 "multiply"
    pin 8200258 data-in "left" "i32" ""
    endpin
    pin 8200259 data-in "right" "i32" "1"
    endpin
    pin 8200260 data-out "value" "i32" ""
    endpin
  endnode
  node 8309017 "return"
    pin 8200261 exec-in "in" "" ""
    endpin
    pin 8200262 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200241 8200261
  edge 8200242 8200243
  edge 8200245 8200246
  edge 8200248 8200249
  edge 8200251 8200252
  edge 8200254 8200255
  edge 8200257 8200258
  edge 8200260 8200262
endgraph
graph 8100011 function "Randomized arithmetic 10"
  node 8310010 "entry"
    pin 8200263 exec-out "then" "" ""
    endpin
    pin 8200264 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8310011 "subtract"
    pin 8200265 data-in "left" "i32" ""
    endpin
    pin 8200266 data-in "right" "i32" "0"
    endpin
    pin 8200267 data-out "value" "i32" ""
    endpin
  endnode
  node 8310012 "add"
    pin 8200268 data-in "left" "i32" ""
    endpin
    pin 8200269 data-in "right" "i32" "2"
    endpin
    pin 8200270 data-out "value" "i32" ""
    endpin
  endnode
  node 8310013 "add"
    pin 8200271 data-in "left" "i32" ""
    endpin
    pin 8200272 data-in "right" "i32" "0"
    endpin
    pin 8200273 data-out "value" "i32" ""
    endpin
  endnode
  node 8310014 "add"
    pin 8200274 data-in "left" "i32" ""
    endpin
    pin 8200275 data-in "right" "i32" "-1"
    endpin
    pin 8200276 data-out "value" "i32" ""
    endpin
  endnode
  node 8310015 "subtract"
    pin 8200277 data-in "left" "i32" ""
    endpin
    pin 8200278 data-in "right" "i32" "3"
    endpin
    pin 8200279 data-out "value" "i32" ""
    endpin
  endnode
  node 8310016 "multiply"
    pin 8200280 data-in "left" "i32" ""
    endpin
    pin 8200281 data-in "right" "i32" "0"
    endpin
    pin 8200282 data-out "value" "i32" ""
    endpin
  endnode
  node 8310017 "subtract"
    pin 8200283 data-in "left" "i32" ""
    endpin
    pin 8200284 data-in "right" "i32" "4"
    endpin
    pin 8200285 data-out "value" "i32" ""
    endpin
  endnode
  node 8310018 "subtract"
    pin 8200286 data-in "left" "i32" ""
    endpin
    pin 8200287 data-in "right" "i32" "3"
    endpin
    pin 8200288 data-out "value" "i32" ""
    endpin
  endnode
  node 8310019 "subtract"
    pin 8200289 data-in "left" "i32" ""
    endpin
    pin 8200290 data-in "right" "i32" "3"
    endpin
    pin 8200291 data-out "value" "i32" ""
    endpin
  endnode
  node 8310020 "add"
    pin 8200292 data-in "left" "i32" ""
    endpin
    pin 8200293 data-in "right" "i32" "1"
    endpin
    pin 8200294 data-out "value" "i32" ""
    endpin
  endnode
  node 8310021 "return"
    pin 8200295 exec-in "in" "" ""
    endpin
    pin 8200296 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200263 8200295
  edge 8200264 8200265
  edge 8200267 8200268
  edge 8200270 8200271
  edge 8200273 8200274
  edge 8200276 8200277
  edge 8200279 8200280
  edge 8200282 8200283
  edge 8200285 8200286
  edge 8200288 8200289
  edge 8200291 8200292
  edge 8200294 8200296
endgraph
graph 8100012 function "Randomized arithmetic 11"
  node 8311010 "entry"
    pin 8200297 exec-out "then" "" ""
    endpin
    pin 8200298 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8311011 "subtract"
    pin 8200299 data-in "left" "i32" ""
    endpin
    pin 8200300 data-in "right" "i32" "4"
    endpin
    pin 8200301 data-out "value" "i32" ""
    endpin
  endnode
  node 8311012 "add"
    pin 8200302 data-in "left" "i32" ""
    endpin
    pin 8200303 data-in "right" "i32" "-2"
    endpin
    pin 8200304 data-out "value" "i32" ""
    endpin
  endnode
  node 8311013 "subtract"
    pin 8200305 data-in "left" "i32" ""
    endpin
    pin 8200306 data-in "right" "i32" "1"
    endpin
    pin 8200307 data-out "value" "i32" ""
    endpin
  endnode
  node 8311014 "multiply"
    pin 8200308 data-in "left" "i32" ""
    endpin
    pin 8200309 data-in "right" "i32" "-1"
    endpin
    pin 8200310 data-out "value" "i32" ""
    endpin
  endnode
  node 8311015 "multiply"
    pin 8200311 data-in "left" "i32" ""
    endpin
    pin 8200312 data-in "right" "i32" "1"
    endpin
    pin 8200313 data-out "value" "i32" ""
    endpin
  endnode
  node 8311016 "add"
    pin 8200314 data-in "left" "i32" ""
    endpin
    pin 8200315 data-in "right" "i32" "0"
    endpin
    pin 8200316 data-out "value" "i32" ""
    endpin
  endnode
  node 8311017 "multiply"
    pin 8200317 data-in "left" "i32" ""
    endpin
    pin 8200318 data-in "right" "i32" "-2"
    endpin
    pin 8200319 data-out "value" "i32" ""
    endpin
  endnode
  node 8311018 "multiply"
    pin 8200320 data-in "left" "i32" ""
    endpin
    pin 8200321 data-in "right" "i32" "-1"
    endpin
    pin 8200322 data-out "value" "i32" ""
    endpin
  endnode
  node 8311019 "add"
    pin 8200323 data-in "left" "i32" ""
    endpin
    pin 8200324 data-in "right" "i32" "1"
    endpin
    pin 8200325 data-out "value" "i32" ""
    endpin
  endnode
  node 8311020 "subtract"
    pin 8200326 data-in "left" "i32" ""
    endpin
    pin 8200327 data-in "right" "i32" "-2"
    endpin
    pin 8200328 data-out "value" "i32" ""
    endpin
  endnode
  node 8311021 "return"
    pin 8200329 exec-in "in" "" ""
    endpin
    pin 8200330 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200297 8200329
  edge 8200298 8200299
  edge 8200301 8200302
  edge 8200304 8200305
  edge 8200307 8200308
  edge 8200310 8200311
  edge 8200313 8200314
  edge 8200316 8200317
  edge 8200319 8200320
  edge 8200322 8200323
  edge 8200325 8200326
  edge 8200328 8200330
endgraph
graph 8100013 function "Randomized arithmetic 12"
  node 8312010 "entry"
    pin 8200331 exec-out "then" "" ""
    endpin
    pin 8200332 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8312011 "subtract"
    pin 8200333 data-in "left" "i32" ""
    endpin
    pin 8200334 data-in "right" "i32" "1"
    endpin
    pin 8200335 data-out "value" "i32" ""
    endpin
  endnode
  node 8312012 "subtract"
    pin 8200336 data-in "left" "i32" ""
    endpin
    pin 8200337 data-in "right" "i32" "-4"
    endpin
    pin 8200338 data-out "value" "i32" ""
    endpin
  endnode
  node 8312013 "add"
    pin 8200339 data-in "left" "i32" ""
    endpin
    pin 8200340 data-in "right" "i32" "1"
    endpin
    pin 8200341 data-out "value" "i32" ""
    endpin
  endnode
  node 8312014 "multiply"
    pin 8200342 data-in "left" "i32" ""
    endpin
    pin 8200343 data-in "right" "i32" "2"
    endpin
    pin 8200344 data-out "value" "i32" ""
    endpin
  endnode
  node 8312015 "add"
    pin 8200345 data-in "left" "i32" ""
    endpin
    pin 8200346 data-in "right" "i32" "0"
    endpin
    pin 8200347 data-out "value" "i32" ""
    endpin
  endnode
  node 8312016 "subtract"
    pin 8200348 data-in "left" "i32" ""
    endpin
    pin 8200349 data-in "right" "i32" "3"
    endpin
    pin 8200350 data-out "value" "i32" ""
    endpin
  endnode
  node 8312017 "multiply"
    pin 8200351 data-in "left" "i32" ""
    endpin
    pin 8200352 data-in "right" "i32" "1"
    endpin
    pin 8200353 data-out "value" "i32" ""
    endpin
  endnode
  node 8312018 "multiply"
    pin 8200354 data-in "left" "i32" ""
    endpin
    pin 8200355 data-in "right" "i32" "-2"
    endpin
    pin 8200356 data-out "value" "i32" ""
    endpin
  endnode
  node 8312019 "subtract"
    pin 8200357 data-in "left" "i32" ""
    endpin
    pin 8200358 data-in "right" "i32" "0"
    endpin
    pin 8200359 data-out "value" "i32" ""
    endpin
  endnode
  node 8312020 "multiply"
    pin 8200360 data-in "left" "i32" ""
    endpin
    pin 8200361 data-in "right" "i32" "2"
    endpin
    pin 8200362 data-out "value" "i32" ""
    endpin
  endnode
  node 8312021 "multiply"
    pin 8200363 data-in "left" "i32" ""
    endpin
    pin 8200364 data-in "right" "i32" "-1"
    endpin
    pin 8200365 data-out "value" "i32" ""
    endpin
  endnode
  node 8312022 "add"
    pin 8200366 data-in "left" "i32" ""
    endpin
    pin 8200367 data-in "right" "i32" "-4"
    endpin
    pin 8200368 data-out "value" "i32" ""
    endpin
  endnode
  node 8312023 "return"
    pin 8200369 exec-in "in" "" ""
    endpin
    pin 8200370 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200331 8200369
  edge 8200332 8200333
  edge 8200335 8200336
  edge 8200338 8200339
  edge 8200341 8200342
  edge 8200344 8200345
  edge 8200347 8200348
  edge 8200350 8200351
  edge 8200353 8200354
  edge 8200356 8200357
  edge 8200359 8200360
  edge 8200362 8200363
  edge 8200365 8200366
  edge 8200368 8200370
endgraph
graph 8100014 function "Randomized arithmetic 13"
  node 8313010 "entry"
    pin 8200371 exec-out "then" "" ""
    endpin
    pin 8200372 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8313011 "subtract"
    pin 8200373 data-in "left" "i32" ""
    endpin
    pin 8200374 data-in "right" "i32" "-4"
    endpin
    pin 8200375 data-out "value" "i32" ""
    endpin
  endnode
  node 8313012 "subtract"
    pin 8200376 data-in "left" "i32" ""
    endpin
    pin 8200377 data-in "right" "i32" "-1"
    endpin
    pin 8200378 data-out "value" "i32" ""
    endpin
  endnode
  node 8313013 "add"
    pin 8200379 data-in "left" "i32" ""
    endpin
    pin 8200380 data-in "right" "i32" "1"
    endpin
    pin 8200381 data-out "value" "i32" ""
    endpin
  endnode
  node 8313014 "multiply"
    pin 8200382 data-in "left" "i32" ""
    endpin
    pin 8200383 data-in "right" "i32" "2"
    endpin
    pin 8200384 data-out "value" "i32" ""
    endpin
  endnode
  node 8313015 "multiply"
    pin 8200385 data-in "left" "i32" ""
    endpin
    pin 8200386 data-in "right" "i32" "-1"
    endpin
    pin 8200387 data-out "value" "i32" ""
    endpin
  endnode
  node 8313016 "multiply"
    pin 8200388 data-in "left" "i32" ""
    endpin
    pin 8200389 data-in "right" "i32" "-2"
    endpin
    pin 8200390 data-out "value" "i32" ""
    endpin
  endnode
  node 8313017 "subtract"
    pin 8200391 data-in "left" "i32" ""
    endpin
    pin 8200392 data-in "right" "i32" "-1"
    endpin
    pin 8200393 data-out "value" "i32" ""
    endpin
  endnode
  node 8313018 "return"
    pin 8200394 exec-in "in" "" ""
    endpin
    pin 8200395 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200371 8200394
  edge 8200372 8200373
  edge 8200375 8200376
  edge 8200378 8200379
  edge 8200381 8200382
  edge 8200384 8200385
  edge 8200387 8200388
  edge 8200390 8200391
  edge 8200393 8200395
endgraph
graph 8100015 function "Randomized arithmetic 14"
  node 8314010 "entry"
    pin 8200396 exec-out "then" "" ""
    endpin
    pin 8200397 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8314011 "subtract"
    pin 8200398 data-in "left" "i32" ""
    endpin
    pin 8200399 data-in "right" "i32" "-2"
    endpin
    pin 8200400 data-out "value" "i32" ""
    endpin
  endnode
  node 8314012 "subtract"
    pin 8200401 data-in "left" "i32" ""
    endpin
    pin 8200402 data-in "right" "i32" "-4"
    endpin
    pin 8200403 data-out "value" "i32" ""
    endpin
  endnode
  node 8314013 "subtract"
    pin 8200404 data-in "left" "i32" ""
    endpin
    pin 8200405 data-in "right" "i32" "2"
    endpin
    pin 8200406 data-out "value" "i32" ""
    endpin
  endnode
  node 8314014 "add"
    pin 8200407 data-in "left" "i32" ""
    endpin
    pin 8200408 data-in "right" "i32" "1"
    endpin
    pin 8200409 data-out "value" "i32" ""
    endpin
  endnode
  node 8314015 "add"
    pin 8200410 data-in "left" "i32" ""
    endpin
    pin 8200411 data-in "right" "i32" "-2"
    endpin
    pin 8200412 data-out "value" "i32" ""
    endpin
  endnode
  node 8314016 "multiply"
    pin 8200413 data-in "left" "i32" ""
    endpin
    pin 8200414 data-in "right" "i32" "2"
    endpin
    pin 8200415 data-out "value" "i32" ""
    endpin
  endnode
  node 8314017 "subtract"
    pin 8200416 data-in "left" "i32" ""
    endpin
    pin 8200417 data-in "right" "i32" "3"
    endpin
    pin 8200418 data-out "value" "i32" ""
    endpin
  endnode
  node 8314018 "add"
    pin 8200419 data-in "left" "i32" ""
    endpin
    pin 8200420 data-in "right" "i32" "-3"
    endpin
    pin 8200421 data-out "value" "i32" ""
    endpin
  endnode
  node 8314019 "multiply"
    pin 8200422 data-in "left" "i32" ""
    endpin
    pin 8200423 data-in "right" "i32" "0"
    endpin
    pin 8200424 data-out "value" "i32" ""
    endpin
  endnode
  node 8314020 "return"
    pin 8200425 exec-in "in" "" ""
    endpin
    pin 8200426 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200396 8200425
  edge 8200397 8200398
  edge 8200400 8200401
  edge 8200403 8200404
  edge 8200406 8200407
  edge 8200409 8200410
  edge 8200412 8200413
  edge 8200415 8200416
  edge 8200418 8200419
  edge 8200421 8200422
  edge 8200424 8200426
endgraph
graph 8100016 function "Randomized arithmetic 15"
  node 8315010 "entry"
    pin 8200427 exec-out "then" "" ""
    endpin
    pin 8200428 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8315011 "add"
    pin 8200429 data-in "left" "i32" ""
    endpin
    pin 8200430 data-in "right" "i32" "-2"
    endpin
    pin 8200431 data-out "value" "i32" ""
    endpin
  endnode
  node 8315012 "subtract"
    pin 8200432 data-in "left" "i32" ""
    endpin
    pin 8200433 data-in "right" "i32" "0"
    endpin
    pin 8200434 data-out "value" "i32" ""
    endpin
  endnode
  node 8315013 "subtract"
    pin 8200435 data-in "left" "i32" ""
    endpin
    pin 8200436 data-in "right" "i32" "4"
    endpin
    pin 8200437 data-out "value" "i32" ""
    endpin
  endnode
  node 8315014 "multiply"
    pin 8200438 data-in "left" "i32" ""
    endpin
    pin 8200439 data-in "right" "i32" "0"
    endpin
    pin 8200440 data-out "value" "i32" ""
    endpin
  endnode
  node 8315015 "add"
    pin 8200441 data-in "left" "i32" ""
    endpin
    pin 8200442 data-in "right" "i32" "2"
    endpin
    pin 8200443 data-out "value" "i32" ""
    endpin
  endnode
  node 8315016 "subtract"
    pin 8200444 data-in "left" "i32" ""
    endpin
    pin 8200445 data-in "right" "i32" "2"
    endpin
    pin 8200446 data-out "value" "i32" ""
    endpin
  endnode
  node 8315017 "multiply"
    pin 8200447 data-in "left" "i32" ""
    endpin
    pin 8200448 data-in "right" "i32" "-1"
    endpin
    pin 8200449 data-out "value" "i32" ""
    endpin
  endnode
  node 8315018 "multiply"
    pin 8200450 data-in "left" "i32" ""
    endpin
    pin 8200451 data-in "right" "i32" "2"
    endpin
    pin 8200452 data-out "value" "i32" ""
    endpin
  endnode
  node 8315019 "add"
    pin 8200453 data-in "left" "i32" ""
    endpin
    pin 8200454 data-in "right" "i32" "-3"
    endpin
    pin 8200455 data-out "value" "i32" ""
    endpin
  endnode
  node 8315020 "return"
    pin 8200456 exec-in "in" "" ""
    endpin
    pin 8200457 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200427 8200456
  edge 8200428 8200429
  edge 8200431 8200432
  edge 8200434 8200435
  edge 8200437 8200438
  edge 8200440 8200441
  edge 8200443 8200444
  edge 8200446 8200447
  edge 8200449 8200450
  edge 8200452 8200453
  edge 8200455 8200457
endgraph
graph 8100017 function "Randomized arithmetic 16"
  node 8316010 "entry"
    pin 8200458 exec-out "then" "" ""
    endpin
    pin 8200459 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8316011 "subtract"
    pin 8200460 data-in "left" "i32" ""
    endpin
    pin 8200461 data-in "right" "i32" "2"
    endpin
    pin 8200462 data-out "value" "i32" ""
    endpin
  endnode
  node 8316012 "multiply"
    pin 8200463 data-in "left" "i32" ""
    endpin
    pin 8200464 data-in "right" "i32" "2"
    endpin
    pin 8200465 data-out "value" "i32" ""
    endpin
  endnode
  node 8316013 "subtract"
    pin 8200466 data-in "left" "i32" ""
    endpin
    pin 8200467 data-in "right" "i32" "-1"
    endpin
    pin 8200468 data-out "value" "i32" ""
    endpin
  endnode
  node 8316014 "multiply"
    pin 8200469 data-in "left" "i32" ""
    endpin
    pin 8200470 data-in "right" "i32" "-1"
    endpin
    pin 8200471 data-out "value" "i32" ""
    endpin
  endnode
  node 8316015 "add"
    pin 8200472 data-in "left" "i32" ""
    endpin
    pin 8200473 data-in "right" "i32" "3"
    endpin
    pin 8200474 data-out "value" "i32" ""
    endpin
  endnode
  node 8316016 "add"
    pin 8200475 data-in "left" "i32" ""
    endpin
    pin 8200476 data-in "right" "i32" "-4"
    endpin
    pin 8200477 data-out "value" "i32" ""
    endpin
  endnode
  node 8316017 "multiply"
    pin 8200478 data-in "left" "i32" ""
    endpin
    pin 8200479 data-in "right" "i32" "1"
    endpin
    pin 8200480 data-out "value" "i32" ""
    endpin
  endnode
  node 8316018 "subtract"
    pin 8200481 data-in "left" "i32" ""
    endpin
    pin 8200482 data-in "right" "i32" "-2"
    endpin
    pin 8200483 data-out "value" "i32" ""
    endpin
  endnode
  node 8316019 "subtract"
    pin 8200484 data-in "left" "i32" ""
    endpin
    pin 8200485 data-in "right" "i32" "0"
    endpin
    pin 8200486 data-out "value" "i32" ""
    endpin
  endnode
  node 8316020 "subtract"
    pin 8200487 data-in "left" "i32" ""
    endpin
    pin 8200488 data-in "right" "i32" "-1"
    endpin
    pin 8200489 data-out "value" "i32" ""
    endpin
  endnode
  node 8316021 "add"
    pin 8200490 data-in "left" "i32" ""
    endpin
    pin 8200491 data-in "right" "i32" "1"
    endpin
    pin 8200492 data-out "value" "i32" ""
    endpin
  endnode
  node 8316022 "return"
    pin 8200493 exec-in "in" "" ""
    endpin
    pin 8200494 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200458 8200493
  edge 8200459 8200460
  edge 8200462 8200463
  edge 8200465 8200466
  edge 8200468 8200469
  edge 8200471 8200472
  edge 8200474 8200475
  edge 8200477 8200478
  edge 8200480 8200481
  edge 8200483 8200484
  edge 8200486 8200487
  edge 8200489 8200490
  edge 8200492 8200494
endgraph
graph 8100018 function "Randomized arithmetic 17"
  node 8317010 "entry"
    pin 8200495 exec-out "then" "" ""
    endpin
    pin 8200496 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8317011 "subtract"
    pin 8200497 data-in "left" "i32" ""
    endpin
    pin 8200498 data-in "right" "i32" "1"
    endpin
    pin 8200499 data-out "value" "i32" ""
    endpin
  endnode
  node 8317012 "subtract"
    pin 8200500 data-in "left" "i32" ""
    endpin
    pin 8200501 data-in "right" "i32" "-1"
    endpin
    pin 8200502 data-out "value" "i32" ""
    endpin
  endnode
  node 8317013 "add"
    pin 8200503 data-in "left" "i32" ""
    endpin
    pin 8200504 data-in "right" "i32" "1"
    endpin
    pin 8200505 data-out "value" "i32" ""
    endpin
  endnode
  node 8317014 "subtract"
    pin 8200506 data-in "left" "i32" ""
    endpin
    pin 8200507 data-in "right" "i32" "4"
    endpin
    pin 8200508 data-out "value" "i32" ""
    endpin
  endnode
  node 8317015 "add"
    pin 8200509 data-in "left" "i32" ""
    endpin
    pin 8200510 data-in "right" "i32" "-4"
    endpin
    pin 8200511 data-out "value" "i32" ""
    endpin
  endnode
  node 8317016 "multiply"
    pin 8200512 data-in "left" "i32" ""
    endpin
    pin 8200513 data-in "right" "i32" "0"
    endpin
    pin 8200514 data-out "value" "i32" ""
    endpin
  endnode
  node 8317017 "multiply"
    pin 8200515 data-in "left" "i32" ""
    endpin
    pin 8200516 data-in "right" "i32" "2"
    endpin
    pin 8200517 data-out "value" "i32" ""
    endpin
  endnode
  node 8317018 "add"
    pin 8200518 data-in "left" "i32" ""
    endpin
    pin 8200519 data-in "right" "i32" "-2"
    endpin
    pin 8200520 data-out "value" "i32" ""
    endpin
  endnode
  node 8317019 "multiply"
    pin 8200521 data-in "left" "i32" ""
    endpin
    pin 8200522 data-in "right" "i32" "1"
    endpin
    pin 8200523 data-out "value" "i32" ""
    endpin
  endnode
  node 8317020 "return"
    pin 8200524 exec-in "in" "" ""
    endpin
    pin 8200525 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200495 8200524
  edge 8200496 8200497
  edge 8200499 8200500
  edge 8200502 8200503
  edge 8200505 8200506
  edge 8200508 8200509
  edge 8200511 8200512
  edge 8200514 8200515
  edge 8200517 8200518
  edge 8200520 8200521
  edge 8200523 8200525
endgraph
graph 8100019 function "Randomized arithmetic 18"
  node 8318010 "entry"
    pin 8200526 exec-out "then" "" ""
    endpin
    pin 8200527 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8318011 "subtract"
    pin 8200528 data-in "left" "i32" ""
    endpin
    pin 8200529 data-in "right" "i32" "-2"
    endpin
    pin 8200530 data-out "value" "i32" ""
    endpin
  endnode
  node 8318012 "add"
    pin 8200531 data-in "left" "i32" ""
    endpin
    pin 8200532 data-in "right" "i32" "2"
    endpin
    pin 8200533 data-out "value" "i32" ""
    endpin
  endnode
  node 8318013 "subtract"
    pin 8200534 data-in "left" "i32" ""
    endpin
    pin 8200535 data-in "right" "i32" "2"
    endpin
    pin 8200536 data-out "value" "i32" ""
    endpin
  endnode
  node 8318014 "subtract"
    pin 8200537 data-in "left" "i32" ""
    endpin
    pin 8200538 data-in "right" "i32" "1"
    endpin
    pin 8200539 data-out "value" "i32" ""
    endpin
  endnode
  node 8318015 "add"
    pin 8200540 data-in "left" "i32" ""
    endpin
    pin 8200541 data-in "right" "i32" "-3"
    endpin
    pin 8200542 data-out "value" "i32" ""
    endpin
  endnode
  node 8318016 "multiply"
    pin 8200543 data-in "left" "i32" ""
    endpin
    pin 8200544 data-in "right" "i32" "-2"
    endpin
    pin 8200545 data-out "value" "i32" ""
    endpin
  endnode
  node 8318017 "return"
    pin 8200546 exec-in "in" "" ""
    endpin
    pin 8200547 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200526 8200546
  edge 8200527 8200528
  edge 8200530 8200531
  edge 8200533 8200534
  edge 8200536 8200537
  edge 8200539 8200540
  edge 8200542 8200543
  edge 8200545 8200547
endgraph
graph 8100020 function "Randomized arithmetic 19"
  node 8319010 "entry"
    pin 8200548 exec-out "then" "" ""
    endpin
    pin 8200549 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8319011 "subtract"
    pin 8200550 data-in "left" "i32" ""
    endpin
    pin 8200551 data-in "right" "i32" "0"
    endpin
    pin 8200552 data-out "value" "i32" ""
    endpin
  endnode
  node 8319012 "multiply"
    pin 8200553 data-in "left" "i32" ""
    endpin
    pin 8200554 data-in "right" "i32" "0"
    endpin
    pin 8200555 data-out "value" "i32" ""
    endpin
  endnode
  node 8319013 "multiply"
    pin 8200556 data-in "left" "i32" ""
    endpin
    pin 8200557 data-in "right" "i32" "2"
    endpin
    pin 8200558 data-out "value" "i32" ""
    endpin
  endnode
  node 8319014 "multiply"
    pin 8200559 data-in "left" "i32" ""
    endpin
    pin 8200560 data-in "right" "i32" "-1"
    endpin
    pin 8200561 data-out "value" "i32" ""
    endpin
  endnode
  node 8319015 "add"
    pin 8200562 data-in "left" "i32" ""
    endpin
    pin 8200563 data-in "right" "i32" "3"
    endpin
    pin 8200564 data-out "value" "i32" ""
    endpin
  endnode
  node 8319016 "subtract"
    pin 8200565 data-in "left" "i32" ""
    endpin
    pin 8200566 data-in "right" "i32" "0"
    endpin
    pin 8200567 data-out "value" "i32" ""
    endpin
  endnode
  node 8319017 "add"
    pin 8200568 data-in "left" "i32" ""
    endpin
    pin 8200569 data-in "right" "i32" "-3"
    endpin
    pin 8200570 data-out "value" "i32" ""
    endpin
  endnode
  node 8319018 "subtract"
    pin 8200571 data-in "left" "i32" ""
    endpin
    pin 8200572 data-in "right" "i32" "3"
    endpin
    pin 8200573 data-out "value" "i32" ""
    endpin
  endnode
  node 8319019 "return"
    pin 8200574 exec-in "in" "" ""
    endpin
    pin 8200575 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200548 8200574
  edge 8200549 8200550
  edge 8200552 8200553
  edge 8200555 8200556
  edge 8200558 8200559
  edge 8200561 8200562
  edge 8200564 8200565
  edge 8200567 8200568
  edge 8200570 8200571
  edge 8200573 8200575
endgraph
graph 8100021 function "Randomized arithmetic 20"
  node 8320010 "entry"
    pin 8200576 exec-out "then" "" ""
    endpin
    pin 8200577 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8320011 "subtract"
    pin 8200578 data-in "left" "i32" ""
    endpin
    pin 8200579 data-in "right" "i32" "4"
    endpin
    pin 8200580 data-out "value" "i32" ""
    endpin
  endnode
  node 8320012 "add"
    pin 8200581 data-in "left" "i32" ""
    endpin
    pin 8200582 data-in "right" "i32" "-3"
    endpin
    pin 8200583 data-out "value" "i32" ""
    endpin
  endnode
  node 8320013 "multiply"
    pin 8200584 data-in "left" "i32" ""
    endpin
    pin 8200585 data-in "right" "i32" "1"
    endpin
    pin 8200586 data-out "value" "i32" ""
    endpin
  endnode
  node 8320014 "add"
    pin 8200587 data-in "left" "i32" ""
    endpin
    pin 8200588 data-in "right" "i32" "4"
    endpin
    pin 8200589 data-out "value" "i32" ""
    endpin
  endnode
  node 8320015 "multiply"
    pin 8200590 data-in "left" "i32" ""
    endpin
    pin 8200591 data-in "right" "i32" "-2"
    endpin
    pin 8200592 data-out "value" "i32" ""
    endpin
  endnode
  node 8320016 "add"
    pin 8200593 data-in "left" "i32" ""
    endpin
    pin 8200594 data-in "right" "i32" "-2"
    endpin
    pin 8200595 data-out "value" "i32" ""
    endpin
  endnode
  node 8320017 "add"
    pin 8200596 data-in "left" "i32" ""
    endpin
    pin 8200597 data-in "right" "i32" "-2"
    endpin
    pin 8200598 data-out "value" "i32" ""
    endpin
  endnode
  node 8320018 "add"
    pin 8200599 data-in "left" "i32" ""
    endpin
    pin 8200600 data-in "right" "i32" "4"
    endpin
    pin 8200601 data-out "value" "i32" ""
    endpin
  endnode
  node 8320019 "return"
    pin 8200602 exec-in "in" "" ""
    endpin
    pin 8200603 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200576 8200602
  edge 8200577 8200578
  edge 8200580 8200581
  edge 8200583 8200584
  edge 8200586 8200587
  edge 8200589 8200590
  edge 8200592 8200593
  edge 8200595 8200596
  edge 8200598 8200599
  edge 8200601 8200603
endgraph
graph 8100022 function "Randomized arithmetic 21"
  node 8321010 "entry"
    pin 8200604 exec-out "then" "" ""
    endpin
    pin 8200605 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8321011 "subtract"
    pin 8200606 data-in "left" "i32" ""
    endpin
    pin 8200607 data-in "right" "i32" "4"
    endpin
    pin 8200608 data-out "value" "i32" ""
    endpin
  endnode
  node 8321012 "add"
    pin 8200609 data-in "left" "i32" ""
    endpin
    pin 8200610 data-in "right" "i32" "3"
    endpin
    pin 8200611 data-out "value" "i32" ""
    endpin
  endnode
  node 8321013 "multiply"
    pin 8200612 data-in "left" "i32" ""
    endpin
    pin 8200613 data-in "right" "i32" "0"
    endpin
    pin 8200614 data-out "value" "i32" ""
    endpin
  endnode
  node 8321014 "add"
    pin 8200615 data-in "left" "i32" ""
    endpin
    pin 8200616 data-in "right" "i32" "-4"
    endpin
    pin 8200617 data-out "value" "i32" ""
    endpin
  endnode
  node 8321015 "subtract"
    pin 8200618 data-in "left" "i32" ""
    endpin
    pin 8200619 data-in "right" "i32" "2"
    endpin
    pin 8200620 data-out "value" "i32" ""
    endpin
  endnode
  node 8321016 "multiply"
    pin 8200621 data-in "left" "i32" ""
    endpin
    pin 8200622 data-in "right" "i32" "1"
    endpin
    pin 8200623 data-out "value" "i32" ""
    endpin
  endnode
  node 8321017 "return"
    pin 8200624 exec-in "in" "" ""
    endpin
    pin 8200625 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200604 8200624
  edge 8200605 8200606
  edge 8200608 8200609
  edge 8200611 8200612
  edge 8200614 8200615
  edge 8200617 8200618
  edge 8200620 8200621
  edge 8200623 8200625
endgraph
graph 8100023 function "Randomized arithmetic 22"
  node 8322010 "entry"
    pin 8200626 exec-out "then" "" ""
    endpin
    pin 8200627 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8322011 "multiply"
    pin 8200628 data-in "left" "i32" ""
    endpin
    pin 8200629 data-in "right" "i32" "-1"
    endpin
    pin 8200630 data-out "value" "i32" ""
    endpin
  endnode
  node 8322012 "add"
    pin 8200631 data-in "left" "i32" ""
    endpin
    pin 8200632 data-in "right" "i32" "4"
    endpin
    pin 8200633 data-out "value" "i32" ""
    endpin
  endnode
  node 8322013 "add"
    pin 8200634 data-in "left" "i32" ""
    endpin
    pin 8200635 data-in "right" "i32" "4"
    endpin
    pin 8200636 data-out "value" "i32" ""
    endpin
  endnode
  node 8322014 "subtract"
    pin 8200637 data-in "left" "i32" ""
    endpin
    pin 8200638 data-in "right" "i32" "4"
    endpin
    pin 8200639 data-out "value" "i32" ""
    endpin
  endnode
  node 8322015 "multiply"
    pin 8200640 data-in "left" "i32" ""
    endpin
    pin 8200641 data-in "right" "i32" "0"
    endpin
    pin 8200642 data-out "value" "i32" ""
    endpin
  endnode
  node 8322016 "multiply"
    pin 8200643 data-in "left" "i32" ""
    endpin
    pin 8200644 data-in "right" "i32" "-2"
    endpin
    pin 8200645 data-out "value" "i32" ""
    endpin
  endnode
  node 8322017 "subtract"
    pin 8200646 data-in "left" "i32" ""
    endpin
    pin 8200647 data-in "right" "i32" "-3"
    endpin
    pin 8200648 data-out "value" "i32" ""
    endpin
  endnode
  node 8322018 "add"
    pin 8200649 data-in "left" "i32" ""
    endpin
    pin 8200650 data-in "right" "i32" "1"
    endpin
    pin 8200651 data-out "value" "i32" ""
    endpin
  endnode
  node 8322019 "return"
    pin 8200652 exec-in "in" "" ""
    endpin
    pin 8200653 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200626 8200652
  edge 8200627 8200628
  edge 8200630 8200631
  edge 8200633 8200634
  edge 8200636 8200637
  edge 8200639 8200640
  edge 8200642 8200643
  edge 8200645 8200646
  edge 8200648 8200649
  edge 8200651 8200653
endgraph
graph 8100024 function "Randomized arithmetic 23"
  node 8323010 "entry"
    pin 8200654 exec-out "then" "" ""
    endpin
    pin 8200655 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 8323011 "subtract"
    pin 8200656 data-in "left" "i32" ""
    endpin
    pin 8200657 data-in "right" "i32" "-2"
    endpin
    pin 8200658 data-out "value" "i32" ""
    endpin
  endnode
  node 8323012 "add"
    pin 8200659 data-in "left" "i32" ""
    endpin
    pin 8200660 data-in "right" "i32" "3"
    endpin
    pin 8200661 data-out "value" "i32" ""
    endpin
  endnode
  node 8323013 "add"
    pin 8200662 data-in "left" "i32" ""
    endpin
    pin 8200663 data-in "right" "i32" "-2"
    endpin
    pin 8200664 data-out "value" "i32" ""
    endpin
  endnode
  node 8323014 "subtract"
    pin 8200665 data-in "left" "i32" ""
    endpin
    pin 8200666 data-in "right" "i32" "-3"
    endpin
    pin 8200667 data-out "value" "i32" ""
    endpin
  endnode
  node 8323015 "subtract"
    pin 8200668 data-in "left" "i32" ""
    endpin
    pin 8200669 data-in "right" "i32" "3"
    endpin
    pin 8200670 data-out "value" "i32" ""
    endpin
  endnode
  node 8323016 "add"
    pin 8200671 data-in "left" "i32" ""
    endpin
    pin 8200672 data-in "right" "i32" "3"
    endpin
    pin 8200673 data-out "value" "i32" ""
    endpin
  endnode
  node 8323017 "multiply"
    pin 8200674 data-in "left" "i32" ""
    endpin
    pin 8200675 data-in "right" "i32" "-1"
    endpin
    pin 8200676 data-out "value" "i32" ""
    endpin
  endnode
  node 8323018 "return"
    pin 8200677 exec-in "in" "" ""
    endpin
    pin 8200678 data-in "value" "i32" ""
    endpin
  endnode
  edge 8200654 8200677
  edge 8200655 8200656
  edge 8200658 8200659
  edge 8200661 8200662
  edge 8200664 8200665
  edge 8200667 8200668
  edge 8200670 8200671
  edge 8200673 8200674
  edge 8200676 8200678
endgraph
