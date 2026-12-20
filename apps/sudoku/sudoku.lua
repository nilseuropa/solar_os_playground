-- Sudoku for SolarOS, playable by touch or keyboard in portrait and landscape.
-- Run with playground run sudoku. See README.md for controls.
--
-- Input: tap a number on the pad to pick it (it lights up on the board, and every cell holding it
-- turns dark), then tap any empty cell to put it there. Tap a cell holding that number to clear it.
-- Tap the same pad number again to put it down. With no number picked, tapping a cell just selects it
-- (use ERASE / HINT as before).
--
-- Puzzles: 60 base puzzles are scrambled every game (digits relabelled, rows and columns shuffled
-- inside their bands, bands shuffled, optional transpose). That keeps each puzzle uniquely solvable and the
-- same difficulty, but looks completely different, so the supply is effectively endless.
local solaros = require("solaros")
local rawgfx, input, storage = solaros.gfx, solaros.input, solaros.storage

-- Layout is designed in "units": 400x240 in landscape, 240x400 in portrait (see build_layout).
-- K converts units to pixels and is chosen so the whole design fits the canvas on BOTH axes;
-- OX/OY centre it. Drawing (below) and touch (to_units) use this one transform.
local K, OX, OY = 1, 0, 0
local gfx = setmetatable({
  fill_rect = function(x, y, w, h) rawgfx.fill_rect(OX + x * K // 1, OY + y * K // 1, math.max(1, w * K // 1), math.max(1, h * K // 1)) end,
  rect = function(x, y, w, h) rawgfx.rect(OX + x * K // 1, OY + y * K // 1, math.max(1, w * K // 1), math.max(1, h * K // 1)) end,
  text = function(x, y, t) rawgfx.text(OX + x * K // 1, OY + y * K // 1, t) end,
}, { __index = rawgfx })

local PUZZLES = {
  easy = {
    {"800040759107680000503007618760002000080009460012064873270050900639001007400908020", "826143759197685234543297618764832195385719462912564873278356941639421587451978326"},
    {"093850426407290108602004000501700000028501040006089005200630004834902500065040000", "193857426457296138682314957541723689928561743376489215219635874834972561765148392"},
    {"009063000450201000682050304807090260200100040300007001026340089901000502530910406", "179463825453281697682759314817594263295136748364827951726345189941678532538912476"},
    {"014006080038047106607800320003400090180003642460029800000002009090070400870014030", "214536987938247156657891324723468591189753642465129873541382769392675418876914235"},
    {"890420517004000206000000090508900023040030169609201850061095302900002680382016905", "896423517754189236123657498518964723247538169639271854461895372975342681382716945"},
    {"950840006007009004300621507003472000728000005000560020005900841890704350400005670", "952847136617359284384621597563472918728193465149568723275936841896714352431285679"},
    {"103254090408000020072380400609420035047005900010008000034190658020000300900003204", "163254897498761523572389461689427135347615982215938746734192658821546379956873214"},
    {"000046010842500007610800004209300000060978040304160059006020900590431002700689435", "957246318842513697613897524289354176165978243374162859436725981598431762721689435"},
    {"530907160000000074600010005080100749700090503900070080003705091100029000297000006", "532947168819256374674318925385162749726894513941573682463785291158629437297431856"},
    {"000530090042900500009200031876025140900086005053019760428053900130604050000800413", "761538294342961587589247631876325149914786325253419768428153976137694852695872413"},
    {"201403805304680710009000604900750103805906400000030060040000900500040070002000000", "261473895354689712789125634926754183835916427417832569143267958598341276672598341"},
    {"000700812700062430210834000430207500008600320060310090804000260020000000103000000", "346759812785162439219834657431297586978645321562318794894571263627983145153426978"},
    {"650000008704010905020000631008031294073020580400006000080060173040000800300005002", "651392748734618925829547631568731294173429586492856317985264173246173859317985462"},
    {"627004985805297610900806307590000062000025400470901000280000700006000008000082501", "627134985835297614914856327593478162168325479472961853281543796356719248749682531"},
    {"000001060176080902200670080500060000063000004021345870000000308407803000009006250", "894231765176584932235679481548762193763198524921345876612957348457823619389416257"},
    {"710042800098367000625100040109706050300025010000010600230070081081004007907050234", "713542896498367125625198743149786352376925418852413679234679581581234967967851234"},
    {"006308070800009016903060804095802761760000203000073580584701600039000157017530400", "146328975872459316953167824395842761768915243421673589584791632639284157217536498"},
    {"000500730410060000057084000300090805709435006501026000020000000078201903000008600", "896512734413769528257384169362197845789435216541826397925673481678241953134958672"},
    {"700023084300006000862040000000200546010000020400009108000070901007694000050031007", "795123684341786295862945713973218546518467329426359178684572931137694852259831467"},
    {"000090027509000100320671080753008290090324000040700063430200900002037658807905002", "186593427579842136324671589753168294698324715241759863435286971912437658867915342"},
  },
  medium = {
    {"900073800701060000003000910040000001000000080809006040300700500500008090004530000", "952173864781964352463285917245897631136452789879316245398741526517628493624539178"},
    {"003000800000900030000804267900000600060570002250001400070058900000000003604000500", "723615894846927135195834267937482651461579382258361479372158946589246713614793528"},
    {"930007680008060100070050390840000500003008000700013028020700001010080009004920050", "932147685458369172176852394841296537293578416765413928529734861317685249684921753"},
    {"000020086070108250860030107207810500504900012016000879700000068008005721001287005", "153724986479168253862539147297816534584973612316452879725391468938645721641287395"},
    {"030060805800400703007005000400012507100900000005000400010000000708000104002800000", "934167825851429763627385941483612597176954382295738416319546278768293154542871639"},
    {"600200400070000002001000009090710000407382050052690730306000007000130046040020180", "638279415974851362521463879893715624467382951152694738316548297289137546745926183"},
    {"007000020450002060000501900080000300000250016003000200002000040000410790008009000", "817396425459872163326541987281967354974253816563184279192735648635418792748629531"},
    {"470500236000000050000000709700000000000870690691020870080103500040258900060009000", "479581236832697154516432789758916423324875691691324875987163542143258967265749318"},
    {"000004361060008090091000000250801000800057400030000010706010040000300000100009000", "578924361362178594491563728254831679819657432637492815786215943925346187143789256"},
    {"030000009091300000000080006700000108006000070000010400002000000100503040480209500", "638754219591326784274981356743695128816432975925817463352148697169573842487269531"},
    {"095000120000020593006000004000302000500000708100054000079008040000010007001600900", "495873126718426593326195874967382415542961738183754269279538641654219387831647952"},
    {"607090003003000600091030004140000008500840000008007406000080005000410700000300080", "687594123453128697291736854149263578576841932328957416712689345835412769964375281"},
    {"040806501056040000810009706000003209023050080078000000030000402000160000000300058", "349876521756241893812539746561483279923657184478912365635798412284165937197324658"},
    {"005460010700050080610970040059237004000000700000000000000000592003000100902100000", "395468217724351689618972345159237864236894751487516923861743592543629178972185436"},
    {"000050009120400053096801000000000090789005314003000705901783000032009007000000031", "348257169127496853596831472215374698789625314463918725951783246632149587874562931"},
    {"293000000004015092000000400019046073000000089560800000400050960906004000025690047", "293467158684315792751928436819246573342571689567839214438752961976184325125693847"},
    {"000900020090032400070400060100200040000006091900004300000007080603810500001000000", "415968723896732415372451968158293647234576891967184352549327186623819574781645239"},
    {"000000039200307000097000000003001800000542003600800104900010600800000500400000002", "154628739268397415397154286543961827781542963629873154932415678876239541415786392"},
    {"300760000100295300400000060000000090000100650050070001073001200902000000000006107", "395764812168295374427813965241658793739142658856379421673581249912437586584926137"},
    {"000307000100498000064502009409001705002980000001005930017800090000070014000000800", "925367148173498256864512379439621785752983461681745932217854693398276514546139827"},
  },
  hard = {
    {"000000800500000002420080310030008097000009005970020100000401080000097200003000500", "391276854586143972427985316632518497148739625975624138269451783854397261713862549"},
    {"050100802070040509000307000000008900020003000600400000260000000830000010007001204", "453196872176842539982357146345218967728963451619475328261584793834729615597631284"},
    {"000047208056002037000000090300020071000001000000000540070300000104000060005890000", "913647258456982137782153496349528671527461389861739542678314925194275863235896714"},
    {"074300009900000046100000003000009010030140000600000005010000068300706000890000004", "274368159953217846168495273487659312539142687621873495712934568345786921896521734"},
    {"200310000000065000050000700000000007093600002400890300010008000000050010364100009", "247319658138765924659284731826543197593671842471892365915438276782956413364127589"},
    {"003260900000000170000309000000006002090000061005008300700803000000000045102500000", "473261958926485173581379624317956482298734561645128397754893216839612745162547839"},
    {"001000056706030000000040000060001900043007800000000020030200000000000098500470003", "491782356786935142325146789267851934943627815158394627834269571672513498519478263"},
    {"490010000080200190006000000020080000005620930000030080000007006000500000050098000", "492813765583276194176459328327985641845621937961734582219347856738562419654198273"},
    {"060000471009000005100302006000009000048000000000730000200070800000160050030200010", "362895471489617235175342986513489627748526193926731548251973864897164352634258719"},
    {"509060700004900001700200000006000500070016300000000080307084000000070004900000008", "529861743684937251713245869236498517478516392195723486367184925852679134941352678"},
    {"006080000000900005001000900500300246600000090037000000000562000302700060800040000", "796285413283914675451637982518379246624851397937426158179562834342798561865143729"},
    {"006500890820100000090067300100090500600000009030600000000004702050000004000070150", "316542897827139645594867321172498536685723419439615278961354782753281964248976153"},
    {"000036080670080000040900000090107030500800604060000000000009000000500701014000502", "251736489679284153843951276492167835537892614168345927725419368986523741314678592"},
    {"200090040010000503700801006004107000690020000080005000000040901009300005000000004", "238596147916274583745831296524187369691423758387965412853642971479318625162759834"},
    {"020530100060700350350001900100326070206000000080150000000078000000000004019000000", "928534167461792358357861942145326879296487513783159426534678291872915634619243785"},
    {"000900000500728001000100000007050028482007000000000009070000000030009605049000307", "714935862563728941928146573397651428482397156156284739675813294231479685849562317"},
    {"040007005000150900000000010600003009409000000200570600020000000308004002000806050", "941637825867152934532948716615483279479261583283579641726315498358794162194826357"},
    {"025000000000000100078005090000710050200000068094000200052401080400000000000083504", "925167843643829175178345692836712459217594368594638217352471986489256731761983524"},
    {"041000600020000307600007000480079000050020000000140000368500004000030009200000080", "741953628825416397693287451482679135157328946936145872368592714574831269219764583"},
    {"020600085600010004000300090001002000590108000000000000005037000080000407060900200", "923674185658219374714385692431752869592168743876493521245837916189526437367941258"},
  },
}

------------------------------------------------------------------ config
local SAVE_DIR  = "/sudoku"
local SAVE_FILE = "/sudoku/save.txt"
local SAVE_ALT  = "/sudoku/save-alt.txt"
local PROG_FILE = "/sudoku/progress.txt"
local PRESS = { down = true, press = true, pressed = true, tap = true, touch = true, click = true }
local DIFFS = { "easy", "medium", "hard" }

------------------------------------------------------------------ layout
local CELL = 24
local P = false                          -- portrait?
local KB = false                         -- a keyboard was ready at start-up: show the key hints on the menu
local UW, UH = 400, 240                  -- canvas size in units
local GX, GY = 12, 12
local PADX, PADY, PADB, PADG = 250, 12, 40, 6
local STAT_X, STAT_Y, STAT_W = 250, 224, 150
local WIN = { x = 250, y = 100, w = 140, h = 70 }
local pad_btns, ctl_btns = {}, {}

local function btn(x, y, w, h, id) return { x = x, y = y, w = w, h = h, id = id } end

local function build_layout()
  pad_btns, ctl_btns = {}, {}
  if P then
    UW, UH = 240, 400
    GX, GY = 12, 12
    PADX, PADY = 12, 244
    STAT_X, STAT_Y, STAT_W = 12, 384, 228
    WIN = { x = 20, y = 90, w = 200, h = 70 }
    for k, id in ipairs({ "undo", "erase", "hint", "new", "quit" }) do
      ctl_btns[k] = btn(152, 244 + (k - 1) * 28, 76, 24, id)
    end
  else
    UW, UH = 400, 240
    GX, GY = 12, 12
    PADX, PADY = 250, 12
    STAT_X, STAT_Y, STAT_W = 250, 224, 150
    WIN = { x = 250, y = 100, w = 140, h = 70 }
    ctl_btns = {
      btn(PADX, 150, 63, 22, "undo"), btn(PADX + 69, 150, 63, 22, "erase"),
      btn(PADX, 176, 63, 22, "hint"), btn(PADX + 69, 176, 63, 22, "new"),
      btn(PADX, 202, 63, 22, "quit"),
    }
  end
  for d = 1, 9 do
    local r, c = (d - 1) // 3, (d - 1) % 3
    pad_btns[d] = btn(PADX + c * (PADB + PADG), PADY + r * (PADB + PADG), PADB, PADB, d)
  end
end

------------------------------------------------------------------ logic (pure)
local function row_of(i) return (i - 1) // 9 end
local function col_of(i) return (i - 1) % 9 end
local function box_of(i) return (row_of(i) // 3) * 3 + col_of(i) // 3 end

local function peers(i, j)
  return row_of(j) == row_of(i) or col_of(j) == col_of(i) or box_of(j) == box_of(i)
end

local function conflicts(cur, i)
  local v = cur[i]
  if v == 0 then return false end
  for j = 1, 81 do
    if j ~= i and cur[j] == v and peers(i, j) then return true end
  end
  return false
end

local function count_digit(cur, d)
  local n = 0
  for i = 1, 81 do if cur[i] == d then n = n + 1 end end
  return n
end

local function parse81(s)
  local t = {}
  for i = 1, 81 do t[i] = tonumber(s:sub(i, i)) or 0 end
  return t
end

local function join81(t) return table.concat(t) end

local function is_solved(cur, sol)
  for i = 1, 81 do if cur[i] ~= sol[i] then return false end end
  return true
end

-- small seeded random numbers (no dependency on math.random behaviour)
local function make_rng(seed)
  local s = math.floor(seed) % 2147483647
  if s <= 0 then s = s + 2147483646 end
  return function(n)               -- 1..n
    s = (s * 48271) % 2147483647
    return (s % n) + 1
  end
end

local function shuffle(t, rnd)
  for i = #t, 2, -1 do
    local j = rnd(i)
    t[i], t[j] = t[j], t[i]
  end
  return t
end

-- new index (1..9) -> old index (0..8), shuffling bands and rows inside bands
local function line_map(rnd)
  local bands = shuffle({ 0, 1, 2 }, rnd)
  local m = {}
  for b = 1, 3 do
    local inner = shuffle({ 0, 1, 2 }, rnd)
    for k = 1, 3 do m[(b - 1) * 3 + k] = bands[b] * 3 + inner[k] end
  end
  return m
end

-- Same puzzle in disguise: still one solution, same difficulty.
local function scramble(puz, sol, rnd)
  local rm, cm = line_map(rnd), line_map(rnd)
  local dp = shuffle({ 1, 2, 3, 4, 5, 6, 7, 8, 9 }, rnd)
  local tr = rnd(2) == 2
  local function conv(t)
    local o = {}
    for r = 1, 9 do
      for c = 1, 9 do
        local v = t[rm[r] * 9 + cm[c] + 1]
        if v ~= 0 then v = dp[v] end
        local rr, cc = r, c
        if tr then rr, cc = c, r end
        o[(rr - 1) * 9 + cc] = v
      end
    end
    return o
  end
  return conv(puz), conv(sol)
end

-- g.digit is the number picked on the pad (nil = none), g.n is the running game number
local function new_game(diff, idx, n, seed)
  local p = PUZZLES[diff][idx]
  local givens, sol = parse81(p[1]), parse81(p[2])
  if seed then givens, sol = scramble(givens, sol, make_rng(seed)) end
  local cur = {}
  for i = 1, 81 do cur[i] = givens[i] end
  return { diff = diff, idx = idx, n = n or idx, givens = givens, sol = sol,
           cur = cur, sel = nil, digit = nil, undo = {}, hint = nil, msg = nil }
end

local function place(g, i, v)
  if g.givens[i] ~= 0 or g.cur[i] == v then return false end
  g.undo[#g.undo + 1] = { i, g.cur[i] }
  if #g.undo > 200 then table.remove(g.undo, 1) end
  g.cur[i] = v
  return true
end

local function undo(g)
  local u = table.remove(g.undo)
  if not u then return nil end
  g.cur[u[1]] = u[2]
  return u[1]
end

-- candidate digits for an empty cell, as a table d -> true
local function cands(cur, i)
  local used = {}
  for j = 1, 81 do
    if cur[j] ~= 0 and peers(i, j) then used[cur[j]] = true end
  end
  local c = {}
  for d = 1, 9 do if not used[d] then c[d] = true end end
  return c
end

local UNITS = {}
for r = 0, 8 do local u = {} for c = 0, 8 do u[#u + 1] = r * 9 + c + 1 end UNITS[#UNITS + 1] = u end
for c = 0, 8 do local u = {} for r = 0, 8 do u[#u + 1] = r * 9 + c + 1 end UNITS[#UNITS + 1] = u end
for b = 0, 8 do
  local u = {}
  for k = 0, 8 do u[#u + 1] = ((b // 3) * 3 + k // 3) * 9 + (b % 3) * 3 + k % 3 + 1 end
  UNITS[#UNITS + 1] = u
end

-- returns cell index, kind  (kind: "wrong" | "single" | "hidden")  or nil
local function find_hint(g)
  local cur = g.cur
  for i = 1, 81 do
    if g.givens[i] == 0 and cur[i] ~= 0 and cur[i] ~= g.sol[i] then return i, "wrong" end
  end
  local cc = {}
  for i = 1, 81 do
    if cur[i] == 0 then
      cc[i] = cands(cur, i)
      local n = 0
      for _ in pairs(cc[i]) do n = n + 1 end
      if n == 1 then return i, "single" end
    end
  end
  for _, u in ipairs(UNITS) do
    for d = 1, 9 do
      local spots, placed = {}, false
      for _, j in ipairs(u) do
        if cur[j] == d then placed = true end
        if cur[j] == 0 and cc[j] and cc[j][d] then spots[#spots + 1] = j end
      end
      if not placed and #spots == 1 then return spots[1], "hidden" end
    end
  end
  return nil
end

------------------------------------------------------------------ storage
local function safe_read(path)
  local ok, data = pcall(storage.read_file, path, 4096)
  if ok and type(data) == "string" and #data > 0 then return data end
  return nil
end

local function safe_write(path, data)
  pcall(storage.makedirs, SAVE_DIR)
  local ok, written = pcall(storage.write_file, path, data)
  return ok and written == #data
end

local save_path, save_sequence = nil, 0

local function save_game(g)
  -- Write to the other slot so the last good game can survive an interrupted save.
  local path = save_path == SAVE_FILE and SAVE_ALT or SAVE_FILE
  local sequence = save_sequence + 1
  -- Record completion too, so Resume won't bring back the previous unfinished board.
  local body = "completed\n"
  if not is_solved(g.cur, g.sol) then
    body = table.concat({ g.diff, tostring(g.idx), join81(g.cur), join81(g.givens), join81(g.sol), tostring(g.n) }, "\n") .. "\n"
  end
  g.save_failed = not safe_write(path, string.format("sudoku-save 1 %d\n", sequence) .. body)
  if not g.save_failed then save_path, save_sequence = path, sequence end
end

local function parse_saved_game(body)
  local diff, idx, cur, gv, sl, n = body:match("^(%a+)\n(%d+)\n(%d+)\n(%d+)\n([1-9]+)\n(%d+)\n$")
  if not diff or #cur ~= 81 or #gv ~= 81 or #sl ~= 81 then return nil end
  idx, n = math.tointeger(tonumber(idx)), math.tointeger(tonumber(n))
  if not (idx and n and n > 0 and PUZZLES[diff] and PUZZLES[diff][idx]) then return nil end

  local current, givens, solution = parse81(cur), parse81(gv), parse81(sl)
  for i = 1, 81 do
    local clue = givens[i]
    -- Player entries may be wrong. The fixed clues must agree with the board and its solution.
    if clue ~= 0 and (clue ~= current[i] or clue ~= solution[i]) then return nil end
    if conflicts(solution, i) then return nil end
  end
  return { diff = diff, idx = idx, n = n, cur = current, givens = givens, sol = solution, undo = {} }
end

local function read_save(path)
  local data = safe_read(path)
  if not data then return nil end
  local generation, body = data:match("^sudoku%-save 1 (%d+)\n(.+)$")
  local sequence = math.tointeger(tonumber(generation))
  if not generation and path == SAVE_FILE then
    -- A complete save in the original format has no sequence header.
    sequence, body = 0, data
  end
  if not sequence or sequence < 0 then return nil end
  if sequence > 0 and body == "completed\n" then return sequence end
  local game = parse_saved_game(body)
  if game then return sequence, game end
end

local function load_game()
  local latest
  for _, path in ipairs({ SAVE_FILE, SAVE_ALT }) do
    local sequence, game = read_save(path)
    if sequence and (not save_path or sequence > save_sequence) then
      latest, save_path, save_sequence = game, path, sequence
    end
  end
  if latest and not is_solved(latest.cur, latest.sol) then return latest end
end

local function read_prog()
  local d = safe_read(PROG_FILE) or ""
  local p = {}
  for k, v in d:gmatch("(%a+)=(%d+)") do p[k] = tonumber(v) end
  return p
end

local function clock_ms()
  for _, n in ipairs({ "uptime_ms", "ticks_ms", "monotonic_ms", "millis", "now_ms" }) do
    local f = solaros.time and solaros.time[n]
    if type(f) == "function" then
      local ok, v = pcall(f)
      if ok and type(v) == "number" then return v end
    end
  end
  return 0
end

-- picks a base puzzle (never the same one twice running) and a fresh scramble seed
local function pick_game(diff)
  local p = read_prog()
  local games = (p.games or 0) + 1
  local seed = games * 7919 + math.floor(clock_ms()) % 1000003 + 17
  local rnd = make_rng(seed)
  local n = #PUZZLES[diff]
  local idx = rnd(n)
  if idx == p[diff] then idx = idx % n + 1 end
  p[diff] = idx
  p.games = games
  safe_write(PROG_FILE, string.format("easy=%d\nmedium=%d\nhard=%d\ngames=%d\n", p.easy or 0, p.medium or 0, p.hard or 0, games))
  return new_game(diff, idx, games, seed + idx)
end

------------------------------------------------------------------ drawing
local W, H

-- Read the canvas size and rebuild the layout. Called at start-up and whenever the screen rotates.
local function setup_canvas()
  W, H = rawgfx.size()
  P = H > W
  build_layout()                          -- sets UW, UH for this orientation
  K = math.min(W / UW, H / UH)            -- fit both axes
  OX = math.floor((W - UW * K) / 2)       -- centre what is left over
  OY = math.floor((H - UH * K) / 2)
end

local SEG = {
  [0] = "abcdef", [1] = "bc", [2] = "abged", [3] = "abgcd", [4] = "fgbc",
  [5] = "afgcd", [6] = "afgedc", [7] = "abc", [8] = "abcdefg", [9] = "abcdfg",
}

local function digit(d, x, y, w, h, t)
  local s = SEG[d]
  if not s then return end
  local mid = y + (h - t) // 2
  local function has(c) return s:find(c, 1, true) ~= nil end
  if has("a") then gfx.fill_rect(x, y, w, t) end
  if has("g") then gfx.fill_rect(x, mid, w, t) end
  if has("d") then gfx.fill_rect(x, y + h - t, w, t) end
  if has("f") then gfx.fill_rect(x, y, t, h // 2 + t // 2) end
  if has("b") then gfx.fill_rect(x + w - t, y, t, h // 2 + t // 2) end
  if has("e") then gfx.fill_rect(x, mid, t, h - (mid - y)) end
  if has("c") then gfx.fill_rect(x + w - t, mid, t, h - (mid - y)) end
end

local function cell_xy(i) return GX + col_of(i) * CELL, GY + row_of(i) * CELL end

local function draw_cell(g, i)
  local x, y = cell_xy(i)
  local selected = (g.sel == i)
  local hinted = g.hint and g.hint.stage == 2 and g.hint.cell == i
  local v = g.cur[i]
  -- digit mode: every cell holding the picked number goes dark
  local lit = g.digit and v == g.digit
  -- cell mode: underline the cells holding the same number as the selected cell
  local same = (not g.digit) and g.sel and g.cur[g.sel] ~= 0 and v == g.cur[g.sel]
  local dark = hinted or lit
  gfx.color(dark and gfx.DARK or (selected and gfx.LIGHT or gfx.WHITE))
  gfx.fill_rect(x + 1, y + 1, CELL - 2, CELL - 2)
  gfx.color(gfx.BLACK)
  gfx.rect(x, y, CELL + 1, CELL + 1)
  if v ~= 0 then
    if dark then gfx.color(gfx.WHITE) end
    digit(v, x + 7, y + 4, 10, 16, g.givens[i] ~= 0 and 3 or 2)
    gfx.color(dark and gfx.WHITE or gfx.BLACK)
    if conflicts(g.cur, i) then
      gfx.rect(x + 2, y + 2, CELL - 3, CELL - 3)
    elseif same and not selected then
      gfx.fill_rect(x + 10, y + 21, 4, 2)
    end
    gfx.color(gfx.BLACK)
  end
end

local function draw_box_lines(g)
  gfx.color(gfx.BLACK)
  for k = 0, 3 do
    local p = k * 3 * CELL
    gfx.fill_rect(GX + p - 1, GY - 1, 2, 9 * CELL + 2)
    gfx.fill_rect(GX - 1, GY + p - 1, 9 * CELL + 2, 2)
  end
  if g.hint then
    local b = box_of(g.hint.cell)
    local bx, by = GX + (b % 3) * 3 * CELL, GY + (b // 3) * 3 * CELL
    gfx.rect(bx + 2, by + 2, 3 * CELL - 3, 3 * CELL - 3)
    gfx.rect(bx + 3, by + 3, 3 * CELL - 5, 3 * CELL - 5)
  end
end

local function draw_button(b, label, enabled)
  gfx.color(gfx.WHITE)
  gfx.fill_rect(b.x, b.y, b.w, b.h)
  gfx.color(enabled == false and gfx.DARK or gfx.BLACK)
  gfx.rect(b.x, b.y, b.w, b.h)
  if label then
    gfx.font(gfx.FONT_BOLD)
    gfx.text(b.x + 6, b.y + b.h // 2 + 4, label)
  end
end

local CTL_LABEL = { undo = "UNDO", erase = "ERASE", hint = "HINT", new = "MENU", quit = "QUIT" }

local function draw_pad_btn(g, d)
  local b = pad_btns[d]
  local done = count_digit(g.cur, d) >= 9
  if g.digit == d then                    -- picked: solid black with a white number
    gfx.color(gfx.BLACK)
    gfx.fill_rect(b.x, b.y, b.w, b.h)
    gfx.color(gfx.WHITE)
    digit(d, b.x + 13, b.y + 9, 14, 22, 3)
    gfx.color(gfx.BLACK)
    return
  end
  draw_button(b, nil, not done)
  gfx.color(done and gfx.DARK or gfx.BLACK)
  digit(d, b.x + 13, b.y + 9, 14, 22, 3)
  gfx.color(gfx.BLACK)
end

local function draw_controls()
  for _, b in ipairs(ctl_btns) do draw_button(b, CTL_LABEL[b.id]) end
end

local function draw_status(g)
  gfx.color(gfx.WHITE)
  gfx.fill_rect(STAT_X, STAT_Y, STAT_W, 16)
  gfx.color(gfx.BLACK)
  gfx.font(gfx.FONT_SMALL)
  -- Give each hint the full line. The font has a fixed pixel size as the board shrinks.
  local message = g.msg or (g.save_failed and "Save failed")
  if not message then
    local filled = 0
    for i = 1, 81 do if g.cur[i] ~= 0 then filled = filled + 1 end end
    message = string.format("%s#%d %d/81", g.diff:sub(1, 1), g.n, filled)
  end
  gfx.text(STAT_X, STAT_Y + 12, message)
end

-- redraw only the cells in `set` (table of index -> true)
local function draw_cells(g, set)
  for i in pairs(set) do draw_cell(g, i) end
  draw_box_lines(g)
  draw_status(g)
  gfx.present()
end

local function draw_all(g)
  gfx.clear(gfx.WHITE)
  for i = 1, 81 do draw_cell(g, i) end
  draw_box_lines(g)
  for d = 1, 9 do draw_pad_btn(g, d) end
  draw_controls()
  draw_status(g)
  gfx.present()
end

-- the "SOLVED!" box (drawn over the board; position follows the current layout)
local function draw_solved()
  gfx.color(gfx.WHITE)
  gfx.fill_rect(WIN.x, WIN.y, WIN.w, WIN.h)
  gfx.color(gfx.BLACK)
  gfx.rect(WIN.x, WIN.y, WIN.w, WIN.h)
  gfx.font(gfx.FONT_BOLD)
  gfx.text(WIN.x + 8, WIN.y + 30, "SOLVED!")
  gfx.text(WIN.x + 8, WIN.y + 52, "tap for menu")
  gfx.present()
end

-- set helpers
local function add_digit(set, cur, d)
  if d and d ~= 0 then for i = 1, 81 do if cur[i] == d then set[i] = true end end end
end
local function add_peers(set, i)
  for j = 1, 81 do if peers(i, j) then set[j] = true end end
end
local function add_box(set, i)
  local b = box_of(i)
  for j = 1, 81 do if box_of(j) == b then set[j] = true end end
end

------------------------------------------------------------------ menu
local menu_btns, resume_btn
local function draw_menu(can_resume)
  gfx.clear(gfx.WHITE)
  gfx.color(gfx.BLACK)
  gfx.font(gfx.FONT_BOLD)
  gfx.text(20, 30, "SUDOKU")
  gfx.text(20, 52, "Pick a difficulty")
  menu_btns, resume_btn = {}, nil
  local bw = P and 200 or 150
  for k, name in ipairs(DIFFS) do
    local b = btn(20, 66 + (k - 1) * 52, bw, 40, name)
    menu_btns[k] = b
    draw_button(b, string.upper(name))
  end
  if can_resume then
    resume_btn = P and btn(20, 66 + 3 * 52, bw, 40, "resume") or btn(210, 66, bw, 40, "resume")
    draw_button(resume_btn, "RESUME")
  end
  local qb = P and btn(20, 66 + 4 * 52, bw, 40, "quit") or btn(210, 170, bw, 40, "quit")
  menu_btns[#menu_btns + 1] = qb
  draw_button(qb, "QUIT")
  if KB then gfx.text(20, P and 372 or 232, "1-3 play, R resume, Q quit") end
  gfx.present()
end

local function hit(b, x, y) return b and x >= b.x and x < b.x + b.w and y >= b.y and y < b.y + b.h end

------------------------------------------------------------------ input
-- No idle timeout: quit from the app when you are done. The loop only wakes every 200 ms.
local TS = 1   -- touch scale: 2 if raw touch coordinates turn out to be double the canvas

-- Touch pixels to layout units: the exact inverse of how gfx draws (same K, same offset).
local function to_units(px, py)
  return (px / TS - OX) / K, (py / TS - OY) / K
end

-- True if a ready input source of this class ("touch", "keyboard") is registered. If the list cannot be
-- read at all, return `default` rather than lock a working device out.
local function has_source(class, default)
  if type(input.sources) ~= "function" then return default end
  local ok, list = pcall(input.sources)
  if not ok or type(list) ~= "table" then return default end
  for _, s in ipairs(list) do
    if type(s) == "table" and s.ready and s.source_class_name == class then return true end
  end
  return false
end

-- Shown when there is neither a touch screen nor a keyboard: say so, then leave after a few seconds.
local function no_input_screen()
  setup_canvas()
  gfx.clear(gfx.WHITE)
  gfx.color(gfx.BLACK)
  gfx.font(gfx.FONT_BOLD)
  gfx.text(20, 30, "SUDOKU")
  gfx.text(20, 60, "No touchscreen or keyboard")
  gfx.text(20, 80, "found. Sudoku needs one.")
  gfx.text(20, 110, "Exiting in a moment.")
  gfx.present()
  local waited = 0
  while not solaros.should_exit() and waited < 15000 do
    input.read(250)
    waited = waited + 250
  end
end

-- Quit swipe: in from the left edge. Gesture field names confirmed on the device (weather.lua v3).
local want_quit = false
local function is_quit(ev)
  if not ev or ev.type ~= "gesture" then return false end
  local gname = string.lower(tostring(ev.gesture_name or ev.name or ""))
  local dir = string.lower(tostring(ev.direction_name or ev.direction or ""))
  return gname:find("edge", 1, true) ~= nil and dir == "east"
end

-- Waits for a tap or a key. Returns the tap's layout coordinates (x, y), or "key" and the key code, or
-- nil to quit (swipe, or the system asked us to exit). After a rotation, on_resize()
-- rebuilds and redraws the layout before the next tap is interpreted.
local has_getch = type(rawgfx.getch) == "function"
local function wait_tap(on_resize)
  while not solaros.should_exit() and not want_quit do
    local code, t0 = nil, clock_ms()
    if has_getch then
      local ok, v = pcall(rawgfx.getch, 100)
      if not ok then has_getch = false
      elseif type(v) == "number" and v > 0 then code = v end
    end
    local ev
    if not code then
      -- getch normally waits out its 100 ms. If it came back at once there is no keyboard to wait on,
      -- so wait here instead of spinning.
      local slow = has_getch and (clock_ms() - t0) >= 80
      ev = input.read((has_getch and slow) and 0 or (has_getch and 100 or 200))
    end
    local cw, ch = rawgfx.size()
    if cw ~= W or ch ~= H then
      TS = 1
      if on_resize then on_resize() end
      W, H = cw, ch          -- make sure we do not loop even without a callback
    end
    if code then return "key", code end
    if is_quit(ev) then want_quit = true; return nil end
    if ev and ev.type == "pointer" and ev.mode == input.MODE_ABSOLUTE then
      if ev.x > W or ev.y > H then TS = 2 end
      if PRESS[string.lower(tostring(ev.action_name or ""))] then
        return to_units(ev.x, ev.y)
      end
    end
  end
end

local function clear_hint(g, set)
  if g.hint then add_box(set, g.hint.cell); g.hint = nil end
end

-- The actions below are shared by taps and keys.

-- Put digit d in cell i (or clear it if it is already there).
local function put_digit(g, i, d, set, redraw_pad)
  if g.givens[i] ~= 0 then
    g.msg = "fixed cell"
    return
  end
  local ov = g.cur[i]
  clear_hint(g, set)
  if place(g, i, (ov == d) and 0 or d) then
    save_game(g)
    set[i] = true; add_peers(set, i)
    add_digit(set, g.cur, d); add_digit(set, g.cur, ov)
    redraw_pad[d] = true
    if ov ~= 0 then redraw_pad[ov] = true end
    if count_digit(g.cur, d) >= 9 then      -- all nine down: put the number away
      if g.digit == d then g.digit = nil end
      add_digit(set, g.cur, d)
      redraw_pad[d] = true
    end
  end
end

local function do_undo(g, set, redraw_pad)
  clear_hint(g, set)
  local ci = g.undo[#g.undo] and g.undo[#g.undo][1]
  local ov = ci and g.cur[ci]
  local i = undo(g)
  if i then
    if not g.digit then g.sel = i end
    save_game(g)
    set[i] = true; add_peers(set, i)
    add_digit(set, g.cur, ov); add_digit(set, g.cur, g.cur[i])
    for d = 1, 9 do redraw_pad[d] = true end
  end
end

local function do_erase(g, set, redraw_pad)
  clear_hint(g, set)
  if g.sel then
    local ov = g.cur[g.sel]
    if place(g, g.sel, 0) then
      save_game(g)
      set[g.sel] = true; add_peers(set, g.sel); add_digit(set, g.cur, ov)
      if ov ~= 0 then redraw_pad[ov] = true end
    end
  else
    g.msg = g.digit and "tap its cell" or "pick a cell"
  end
end

local function do_hint(g, set)
  if g.hint and g.hint.stage == 1 then
    g.hint.stage = 2
    add_box(set, g.hint.cell)
  else
    clear_hint(g, set)
    local i, kind = find_hint(g)
    if i then
      g.hint = { cell = i, stage = 1, kind = kind }
      add_box(set, i)
      g.msg = kind == "wrong" and "check this box" or "look in box"
    else
      g.msg = "no simple move"
    end
  end
  if g.hint and g.hint.stage == 2 then
    g.msg = g.hint.kind == "wrong" and "wrong digit" or "this cell"
  end
end

-- Keyboard play. Arrows move the selected cell (g.sel), 1 to 9 put that digit in it, 0 or Backspace
-- or Delete clear it, H hint, U undo, N new game (menu), Q quit. Returns "menu" or "quit" to leave.
local function handle_key(g, code, set, redraw_pad)
  local dr, dc = 0, 0
  if code == gfx.KEY_UP then dr = -1 elseif code == gfx.KEY_DOWN then dr = 1
  elseif code == gfx.KEY_LEFT then dc = -1 elseif code == gfx.KEY_RIGHT then dc = 1 end
  if dr ~= 0 or dc ~= 0 then
    clear_hint(g, set)
    if g.digit then                          -- leave "number picked" mode, the keys work on the cursor
      local d = g.digit
      g.digit = nil
      add_digit(set, g.cur, d); redraw_pad[d] = true
    end
    local old, new = g.sel, nil
    if not old then
      new = 41                               -- first arrow: start in the middle
    else
      local r, c = row_of(old) + dr, col_of(old) + dc
      new = (r >= 0 and r <= 8 and c >= 0 and c <= 8) and (r * 9 + c + 1) or old
    end
    g.sel = new
    if old then set[old] = true; add_digit(set, g.cur, g.cur[old]) end
    set[new] = true; add_digit(set, g.cur, g.cur[new])
  elseif code >= 49 and code <= 57 then
    if g.sel then put_digit(g, g.sel, code - 48, set, redraw_pad)
    else g.msg = "pick a cell" end
  elseif code == 48 or code == gfx.KEY_DELETE or code == 8 or code == 127 then
    -- SolarOS gives Delete its own key code. Both Backspace bytes also work.
    do_erase(g, set, redraw_pad)
  elseif code == 104 or code == 72 then do_hint(g, set)
  elseif code == 117 or code == 85 then do_undo(g, set, redraw_pad)
  elseif code == 110 or code == 78 then return "menu"
  elseif code == 113 or code == 81 then return "quit"
  end
end

local function run_game(g)
  local function on_resize() setup_canvas(); draw_all(g) end
  draw_all(g)
  input.clear()
  while not solaros.should_exit() do
    local x, y = wait_tap(on_resize)
    if not x then return "quit" end
    local set, redraw_pad = {}, {}
    g.msg = nil
    if x == "key" then
      local leave = handle_key(g, y, set, redraw_pad)
      if leave then return leave end
    elseif x >= GX and x < GX + 9 * CELL and y >= GY and y < GY + 9 * CELL then
      local i = ((y - GY) // CELL) * 9 + ((x - GX) // CELL) + 1
      if g.digit then
        -- digit mode: drop the picked number here, or clear it if it is already here
        put_digit(g, i, g.digit, set, redraw_pad)
      else
        local old = g.sel
        clear_hint(g, set)
        g.sel = i
        if old then set[old] = true; add_digit(set, g.cur, g.cur[old]) end
        set[i] = true; add_digit(set, g.cur, g.cur[i])
      end
    else
      for d = 1, 9 do
        if hit(pad_btns[d], x, y) and count_digit(g.cur, d) < 9 then
          local old = g.digit
          clear_hint(g, set)
          if g.sel then set[g.sel] = true; add_digit(set, g.cur, g.cur[g.sel]); g.sel = nil end
          if old == d then g.digit = nil else g.digit = d end
          add_digit(set, g.cur, old); add_digit(set, g.cur, g.digit)
          redraw_pad[d] = true
          if old then redraw_pad[old] = true end
          g.msg = g.digit and ("number " .. d) or "number off"
        end
      end
      for _, b in ipairs(ctl_btns) do
        if hit(b, x, y) then
          if b.id == "undo" then do_undo(g, set, redraw_pad)
          elseif b.id == "erase" then do_erase(g, set, redraw_pad)
          elseif b.id == "hint" then do_hint(g, set)
          elseif b.id == "new" then
            return "menu"
          elseif b.id == "quit" then
            return "quit"
          end
        end
      end
    end
    draw_cells(g, set)
    for d in pairs(redraw_pad) do draw_pad_btn(g, d) end
    if next(redraw_pad) then gfx.present() end
    if is_solved(g.cur, g.sol) then
      draw_solved()
      wait_tap(function() setup_canvas(); draw_all(g); draw_solved() end)
      if want_quit then return "quit" end
      return "menu"
    end
  end
  return "quit"
end

------------------------------------------------------------------ main
local function main()
  local touch = has_source("touch", true)      -- cannot tell: assume yes
  KB = has_source("keyboard", false)
  if not touch and not KB then return no_input_screen() end
  setup_canvas()
  local resume = load_game()
  local function menu_resize() setup_canvas(); draw_menu(resume ~= nil) end
  while not solaros.should_exit() and not want_quit do
    setup_canvas()
    draw_menu(resume ~= nil)
    input.clear()
    local choice
    while not choice and not solaros.should_exit() do
      local x, y = wait_tap(menu_resize)
      if not x then break end
      if x == "key" then
        if y == 49 then choice = "easy" elseif y == 50 then choice = "medium" elseif y == 51 then choice = "hard"
        elseif (y == 114 or y == 82) and resume then choice = "resume"
        elseif y == 113 or y == 81 then choice = "quit" end
      else
        if hit(resume_btn, x, y) then choice = "resume" end
        for _, b in ipairs(menu_btns) do
          if hit(b, x, y) then choice = b.id end
        end
      end
    end
    if not choice or choice == "quit" then break end
    local g
    if choice == "resume" then g = resume
    else g = pick_game(choice) end
    save_game(g)
    local r = run_game(g)
    resume = (r == "menu" and not is_solved(g.cur, g.sol)) and g or nil
    if r == "quit" then break end
  end
end

rawgfx.begin()
local ok, err = pcall(main)
rawgfx["end"]()
if not ok then error(err) end
