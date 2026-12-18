-- ~/cmd/ai.lua  修改後儲存即可。憑證從私人配置讀取。
local provider = config("provider") or "xfai"
local rounds, budget = 6, 6000  -- 可調整上下文長度
local system = ""  -- 可自訂提示詞
local function setting(name, default)
  local value = config(provider.."."..name)
  if value and value ~= "" then return value end
  return default
end
if input:match("^%s*clear%s*$") then
  context = ""
  return "", "已清空 AI 上下文"
end
if input:match("^%s*$") then return nil, "用法 /ai 問題" end
local past = {}
if context ~= "" then
  for line in context:gmatch("[^\n]+") do past[#past+1] = line end
end
local function message(role, body)
  return '{"role":'..quote(role)..',"content":'..quote(body)..'}'
end
local ask = message("user",input)
local rows = {}
if system ~= "" then rows[1]=message("system",system) end
for _,v in ipairs(past) do rows[#rows+1]=v end
rows[#rows+1]=ask
local messages = "["..table.concat(rows,",").."]"
local answer = ""
if provider == "xfai" then
  local appid,key,secret = setting("appid"),setting("appkey"),setting("appsecret")
  if not (appid and key and secret) then return nil,"請檢查 ~/ai.json 的訊飛憑證" end
  local endpoint = setting("url","wss://spark-api.xf-yun.com/v1.1/chat")
  local domain = setting("version","lite")
  if domain=="general" then domain="lite" end
  local host,path = endpoint:match("^wss://([^/]+)(/[^?]+)$")
  local src = "host: "..host.."\ndate: "..date.."\nGET "..path.." HTTP/1.1"
  local auth = 'api_key="'..key..'", algorithm="hmac-sha256", headers="host date request-line", signature="'..hmac64(secret,src)..'"'
  local url = endpoint.."?authorization="..escape(base64(auth)).."&date="..escape(date).."&host="..escape(host)
  local payload = '{"header":{"app_id":'..quote(appid)..'},"parameter":{"chat":{"domain":'..quote(domain)..'}},"payload":{"message":{"text":'..messages..'}}}'
  websocket(url,payload,function(frame)
    if get(frame,"header.code")~="0" then error("response") end
    answer=answer..(get(frame,"payload.choices.text.0.content") or "")
    return get(frame,"payload.choices.status")=="2"
  end)
elseif provider=="openai" then
  local key=setting("apikey")
  if not key then return nil,"請在 ~/ai.json 填寫 API 金鑰" end
  local url=setting("url","https://api.moonshot.cn"):gsub("/+$","")
  if not url:match("/chat/completions$") then
    url=url..(url:match("/v1$") and "" or "/v1").."/chat/completions"
  end
  local body='{"model":'..quote(setting("model","moonshot-v1-8k"))..',"messages":'..messages..',"stream":false}'
  answer=get(post(url,"Bearer "..key,body),"choices.0.message.content")
end
if not answer or answer=="" then return nil,"AI 未傳回答案" end
past[#past+1]=ask
past[#past+1]=message("assistant",answer)
while #past>0 and (#past>rounds*2 or #table.concat(past,"\n")>budget*3) do
  table.remove(past,1)
  table.remove(past,1)
end
context=table.concat(past,"\n")
return answer
