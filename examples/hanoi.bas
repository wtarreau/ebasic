10 REM Towers of Hanoi with an explicit stack and GOSUB
20 DIM N(20), F(20), T(20), V(20): SP = 0
30 INPUT "Disks"; D: IF D < 1 OR D > 10 THEN 30
40 SP = 1: N(1) = D: F(1) = 1: T(1) = 3: V(1) = 2: M = 0
50 GOSUB 100
60 PRINT M; "moves": END
100 IF N(SP) = 0 THEN RETURN
110 SP = SP + 1: N(SP) = N(SP - 1) - 1: F(SP) = F(SP - 1): T(SP) = V(SP - 1): V(SP) = T(SP - 1)
120 GOSUB 100: SP = SP - 1
130 M = M + 1: IF D <= 3 THEN PRINT "Move disk"; N(SP); "from"; F(SP); "to"; T(SP)
140 SP = SP + 1: N(SP) = N(SP - 1) - 1: F(SP) = V(SP - 1): T(SP) = T(SP - 1): V(SP) = F(SP - 1)
150 GOSUB 100: SP = SP - 1
160 RETURN
