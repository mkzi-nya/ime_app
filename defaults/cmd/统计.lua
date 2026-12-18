-- 讀取引擎寫出的日期、當日字數與累計字數，不保存輸入原文。
local day, today, total = counters()
if input == "今日" then return "今日 "..today.." 字" end
if input == "累計" or input == "累计" then return "累計 "..total.." 字" end
return "今日 "..today.." 字，累計 "..total.." 字"
