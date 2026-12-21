-- Load editable tables. Codes may be repeated or out of order.
local M={}
local function openTable(name)
 local dir=rime_api['get_user_data_dir'] and rime_api['get_user_data_dir']()
 local f=dir and io.open(dir..'/../../config/nya/tables/'..name,'r')
 return f or assert(io.open(rime_api.get_shared_data_dir()..'/'..name,'r'))
end

local function readKeys(name)
 local keys={}
 local file=openTable(name..'.keys')
 for line in file:lines() do
  local k,row=line:gsub('^\239\187\191',''):gsub('\r$',''):match('^([a-z;$]+)\t(.+)$')
  if k and utf8.len(row) then
   if name=='cjtw' then row=row:gsub('[\t ]','') end
   if row~='' then
    keys[k]=keys[k] and (keys[k]..(name=='heom' and '\t' or '')..row) or row
   end
  end
 end
 file:close()
 return keys
end

local function tables(env)
 env.keys=readKeys('cjtw')
 env.heom=readKeys('heom')
 env.wild={}
 _G.cjtw_wildkeys=env.keys
 env.emoji={}
 local f=openTable('cjtw.emoji')
 for row in f:lines() do
  local w,e=row:match('^(%S+) (%S+)')
  if w then env.emoji[w]=e end
 end
 f:close()
end

local function han(u)
 return u==0x3007 or u>=0x3400 and u<=0x4dbf or u>=0x4e00 and u<=0x9fff
  or u>=0xf900 and u<=0xfaff or u>=0x20000 and u<=0x2ee5f
  or u>=0x2f800 and u<=0x2fa1f or u>=0x30000 and u<=0x3347f
end

function M.init(env)
 tables(env)
 env.memory={}
 env.uses={}
 if _G.cjtw_teach then _G.cjtw_teach('','') end
 env.order={}
 local dir=rime_api['get_user_data_dir']()
 local path=dir..'/cjtw-selected.tsv'
 local function remember(k,w,count)
  if not k or #k>72 or not k:match('^%l+$') or not w or #w>72 or w=='' then return end
  for _,u in utf8.codes(w) do
   if not ((u>=0x3400 and u<=0x9fff) or (u>=0x20000 and u<=0x3347f)) then return end
  end
  if env.keys[k] and not (utf8.len(w)==1 and env.keys[k]:find(w,1,true)) then return end
  env.uses[k]=math.min(255,tonumber(count) or (env.memory[k]==w and env.uses[k]+1 or 1))
  env.memory[k]=w
  if _G.cjtw_teach then _G.cjtw_teach(k..':'..env.uses[k],w) end
  for i,v in ipairs(env.order) do if v==k then table.remove(env.order,i);break end end
  env.order[#env.order+1]=k
  if #env.order>1024 then
   local old=table.remove(env.order,1)
   env.memory[old]=nil
   env.uses[old]=nil
   if _G.cjtw_teach then _G.cjtw_teach(old,'') end
  end
 end
 local saved=io.open(path)
 if saved then
  for row in saved:lines() do remember(row:match('^(%l+)%s+(%S+)%s*(%d*)$')) end
  saved:close()
 end
 local function syncNative(teach)
  if type(teach)~='function' then return end
  teach('','')
  for _,key in ipairs(env.order) do
   teach(key..':'..env.uses[key],env.memory[key])
  end
 end
 if _G.cjtw_teach then
  syncNative(_G.cjtw_teach)
 else
  _G.cjtw_pending=function(teach) syncNative(teach) end
 end
 local stats=dir..'/nya-count.tsv'
 local source=io.open(stats,'r')
 env.day=os.date('%Y%m%d');env.today=0;env.total=0
 if source then
  local day,now,total=source:read('*l','*l','*l');source:close()
  env.total=tonumber(total) or 0
  if day==env.day then env.today=tonumber(now) or 0 end
 end
 env.roll=function()
  local day=os.date('%Y%m%d')
  if day~=env.day then env.day=day;env.today=0 end
 end
 env.conn=env.engine.context.commit_notifier:connect(function(ctx)
  local word=ctx:get_commit_text() or ''
  local size=utf8.len(word)
  if size and size>0 and size<=5 and not ctx:get_option('incognito') and not ctx:get_option('ascii_mode') then
   env.roll()
   env.today=env.today+size;env.total=env.total+size
   local out=io.open(stats..'.tmp','w')
   if out then
    out:write(env.day,'\n',env.today,'\n',env.total,'\n')
    if out:close() then os.rename(stats..'.tmp',stats) end
   end
  end
  local previous=env.boundary
  env.boundary=nil
  if ctx:get_property("heom")=="y" or ctx:get_option('ascii_mode') or ctx:get_option('incognito') then return end
  local k,w=ctx.input,word
  if not k or not k:match('^%l+$') or not size or size<1 then return end
  local stamp=io.open(dir..'/cjtw-session','r')
  local session=stamp and stamp:read('*l')
  if stamp then stamp:close() end
  if session=='-' then return end
  if session and _G.cjtw_teach then
   for _,u in utf8.codes(w) do if not han(u) then return end end
   local now=os.time()
   if previous and previous.session==session and now>=previous.time and now-previous.time<=4 then
    _G.cjtw_teach('@',previous.tail..utf8.char(utf8.codepoint(w)))
   end
   env.boundary={session=session,time=now,tail=w:sub(utf8.offset(w,-1))}
  end
 if env.memory[k]==w and env.uses[k]>=255 then return end
  remember(k,w)
  if env.memory[k]~=w or not w or w=='' then return end
  local f=io.open(path..'.tmp','w')
  if f then
   for _,key in ipairs(env.order) do f:write(key,'\t',env.memory[key],'\t',env.uses[key],'\n') end
   if f:close() then os.rename(path..'.tmp',path) end
  end
 end)
end
function M.fini(env)
 if env.conn then env.conn:disconnect() end
end
function M.func(input,env)
 if not env.keys then tables(env) end
 local ctx=env.engine.context
 if ctx:get_property('nya_reload')=='1' then
  ctx:set_property('nya_reload','')
  tables(env)
 end
 local seg=ctx.composition:back()
 if not seg then return end
 local key=ctx.input
 local he=ctx:get_property('heom')=='y'
 if he and key:sub(1,1)=='.' then key=';'..key:sub(2) end
 if not he and not key:match('^[a-z`]+$') then
  for c in input:iter() do yield(c) end
  return
 end
 local out,seen={},{}
 local function append(c)
  if #out>=100 or not c or seen[c.text] then return end
  seen[c.text]=true
  out[#out+1]=c
 end
 local function add(c)
  if seen[c.text] then return end
  append(c)
  local symbol=env.emoji[c.text]
  if symbol and #out==1 then append(Candidate('cjtw_emoji',0,#key,symbol,'')) end
 end
 if key:find('`',1,true) then
  local name=he and 'heom' or 'cjtw'
  local rows=he and env.heom or env.keys
  local slot=name..#key
  if not env.wild[slot] then
   local keys={}
   for k in pairs(rows) do
    if #k==#key and k:match('^[a-z]+$') then keys[#keys+1]=k end
   end
   table.sort(keys)
   env.wild[slot]=keys
  end
  local pattern='^'..key:gsub('`','[a-z]')..'$'
  local function emit(text)
   local c=Candidate('cjtw_wild',0,#key,text,'')
   c.preedit=key:gsub('`','＊');append(c)
  end
  for _,code in ipairs(env.wild[slot]) do
   if code:match(pattern) then
    if he then
     for word in rows[code]:gmatch('[^\t]+') do
      if utf8.len(word)==1 and han(utf8.codepoint(word)) then emit(word) end
     end
    else
     for _,u in utf8.codes(rows[code]) do emit(utf8.char(u)) end
    end
    if #out>=100 then break end
   end
  end
 elseif he then
  local row=env.heom[key]
  if row then
   for text in row:gmatch('[^\t]+') do
    local c=Candidate('heom',0,#key,(text:gsub('\x1e','\n'):gsub(utf8.char(0xe123),string.char(30))),'')
    c.preedit=key;append(c)
   end
  end
  if #out==0 then
   local c=Candidate('heom_empty',0,#key,key,'')
   c.preedit=key;append(c)
  end
 else
 local chars=env.keys[key]
 local chosen=env.memory[key]
 local chosenValid=chosen and (not chars or
  (utf8.len(chosen)==1 and chars:find(chosen,1,true)))
 if chosenValid then add(Candidate('cjtw_user',0,#key,chosen,'')) end
 if chars then
  for _,u in utf8.codes(chars) do add(Candidate('cjtw_single',0,#key,utf8.char(u),'')) end
 end
 for cand in input:iter() do
  if cand.start==0 and cand._end==#key then
   if cand.type=="cjtw" or utf8.len(cand.text)~=1 or #key>5 then add(cand) end
   if #out>=100 then break end
  end
 end
 end
 for _,c in ipairs(out) do yield(c) end
end
return M
