bitforge-source 2
asset 1700 library "Double precision"
graph 1701 function "Preserve negative zero"
  node 1702 "entry"
    pin 1703 exec-out "then" "" ""
    endpin
  endnode
  node 1704 "add"
    pin 1707 data-in "left" "f64" "-0.0"
    endpin
    pin 1708 data-in "right" "f64" "-0.0"
    endpin
    pin 1709 data-out "value" "f64" ""
    endpin
  endnode
  node 1710 "return"
    pin 1711 exec-in "in" "" ""
    endpin
    pin 1712 data-in "value" "f64" ""
    endpin
  endnode
  edge 1703 1711
  edge 1709 1712
endgraph
graph 1720 function "Less than"
  node 1721 "entry"
    pin 1722 exec-out "then" "" ""
    endpin
    pin 1723 data-out "left" "f64" ""
      meta "index" "0"
    endpin
    pin 1724 data-out "right" "f64" ""
      meta "index" "1"
    endpin
  endnode
  node 1725 "less"
    pin 1728 data-in "left" "f64" ""
    endpin
    pin 1729 data-in "right" "f64" ""
    endpin
    pin 1730 data-out "value" "bool" ""
    endpin
  endnode
  node 1731 "return"
    pin 1732 exec-in "in" "" ""
    endpin
    pin 1733 data-in "value" "bool" ""
    endpin
  endnode
  edge 1722 1732
  edge 1723 1728
  edge 1724 1729
  edge 1730 1733
endgraph
graph 1740 function "Scale by two"
  node 1741 "entry"
    pin 1742 exec-out "then" "" ""
    endpin
    pin 1743 data-out "value" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 1744 "multiply"
    pin 1747 data-in "left" "f64" ""
    endpin
    pin 1748 data-in "right" "f64" "2.0"
    endpin
    pin 1749 data-out "value" "f64" ""
    endpin
  endnode
  node 1750 "return"
    pin 1751 exec-in "in" "" ""
    endpin
    pin 1752 data-in "value" "f64" ""
    endpin
  endnode
  edge 1742 1751
  edge 1743 1747
  edge 1749 1752
endgraph
graph 1760 function "Divide"
  node 1761 "entry"
    pin 1762 exec-out "then" "" ""
    endpin
    pin 1763 data-out "numerator" "f64" ""
      meta "index" "0"
    endpin
    pin 1764 data-out "denominator" "f64" ""
      meta "index" "1"
    endpin
  endnode
  node 1765 "divide"
    pin 1768 data-in "left" "f64" ""
    endpin
    pin 1769 data-in "right" "f64" ""
    endpin
    pin 1770 data-out "value" "f64" ""
    endpin
  endnode
  node 1771 "return"
    pin 1772 exec-in "in" "" ""
    endpin
    pin 1773 data-in "value" "f64" ""
    endpin
  endnode
  edge 1762 1772
  edge 1763 1768
  edge 1764 1769
  edge 1770 1773
endgraph
graph 1780 function "Call scale by two"
  node 1781 "entry"
    pin 1782 exec-out "then" "" ""
    endpin
    pin 1783 data-out "value" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 1784 "local"
    pin 1785 data-in "initial" "f64" "0"
    endpin
    pin 1786 data-out "value" "f64" ""
    endpin
  endnode
  node 1787 "call"
    meta "graph" "1740"
    meta "result" "1784"
    pin 1788 exec-in "in" "" ""
    endpin
    pin 1789 data-in "arg0" "f64" ""
    endpin
    pin 1790 exec-out "then" "" ""
    endpin
  endnode
  node 1791 "return"
    pin 1792 exec-in "in" "" ""
    endpin
    pin 1793 data-in "value" "f64" ""
    endpin
  endnode
  edge 1782 1788
  edge 1783 1789
  edge 1786 1793
  edge 1790 1792
endgraph
graph 1901 function "f64 to f32"
  node 1902 "entry"
    pin 1903 exec-out "then" "" ""
    endpin
    pin 1904 data-out "number" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 1905 "convert"
    pin 1906 data-in "input" "f64" ""
    endpin
    pin 1907 data-out "value" "f32" ""
    endpin
  endnode
  node 1908 "return"
    pin 1909 exec-in "in" "" ""
    endpin
    pin 1910 data-in "value" "f32" ""
    endpin
  endnode
  edge 1903 1909
  edge 1904 1906
  edge 1907 1910
endgraph
graph 1921 function "f32 to f64"
  node 1922 "entry"
    pin 1923 exec-out "then" "" ""
    endpin
    pin 1924 data-out "number" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 1925 "convert"
    pin 1926 data-in "input" "f32" ""
    endpin
    pin 1927 data-out "value" "f64" ""
    endpin
  endnode
  node 1928 "return"
    pin 1929 exec-in "in" "" ""
    endpin
    pin 1930 data-in "value" "f64" ""
    endpin
  endnode
  edge 1923 1929
  edge 1924 1926
  edge 1927 1930
endgraph
graph 1941 function "Subtract"
  node 1942 "entry"
    pin 1943 exec-out "then" "" ""
    endpin
    pin 1944 data-out "numerator" "f64" ""
      meta "index" "0"
    endpin
    pin 1945 data-out "denominator" "f64" ""
      meta "index" "1"
    endpin
  endnode
  node 1946 "subtract"
    pin 1949 data-in "left" "f64" ""
    endpin
    pin 1950 data-in "right" "f64" ""
    endpin
    pin 1951 data-out "value" "f64" ""
    endpin
  endnode
  node 1952 "return"
    pin 1953 exec-in "in" "" ""
    endpin
    pin 1954 data-in "value" "f64" ""
    endpin
  endnode
  edge 1943 1953
  edge 1944 1949
  edge 1945 1950
  edge 1951 1954
endgraph
graph 1961 function "Equal"
  node 1962 "entry"
    pin 1963 exec-out "then" "" ""
    endpin
    pin 1964 data-out "left" "f64" ""
      meta "index" "0"
    endpin
    pin 1965 data-out "right" "f64" ""
      meta "index" "1"
    endpin
  endnode
  node 1966 "equal"
    pin 1969 data-in "left" "f64" ""
    endpin
    pin 1970 data-in "right" "f64" ""
    endpin
    pin 1971 data-out "value" "bool" ""
    endpin
  endnode
  node 1972 "return"
    pin 1973 exec-in "in" "" ""
    endpin
    pin 1974 data-in "value" "bool" ""
    endpin
  endnode
  edge 1963 1973
  edge 1964 1969
  edge 1965 1970
  edge 1971 1974
endgraph
