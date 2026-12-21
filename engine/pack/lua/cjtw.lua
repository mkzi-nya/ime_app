local M={}
local function load_engine()
 local path='libcjtw.so'
 local f=io.open('/proc/self/maps')
 if f then
  for row in f:lines() do
   local dir=row:match('(/data/app/[^ ]+/lib/arm64/)librime%.so$')
   if dir then path=dir..'libcjtw.so';break end
  end
  f:close()
 else path='./libcjtw.dylib' end
 local teach=package.loadlib(path,'cjtw_remember')
 if type(teach)=='function' then
  _G.cjtw_teach=teach
  if _G.cjtw_pending then
   local pending=_G.cjtw_pending
   _G.cjtw_pending=nil
   pending(teach)
  end
 end
 return package.loadlib(path,'cjtw_decode')
end
function M.init(env)
 env.decode=load_engine()
 env.lexicon=rime_api.get_user_data_dir()..'/cjtw.bin'
 if env.decode then env.decode(env.lexicon,'') end
end
function M.func(s,seg,env)
 if env.engine.context:get_property('heom')=='y' then
  local c=Candidate('heom_input',seg.start,seg._end,s,'')
  c.quality=999;c.preedit=s;yield(c);return
 end
 if s=="." then yield(Candidate("quick",seg.start,seg._end,"。",""));return end
 if s:find('`',1,true) then yield(Candidate('wild_input',0,#s,s,''));return end
 if _G.cjtw_wildkeys and _G.cjtw_wildkeys[s] then
  yield(Candidate('cjtw_single',seg.start,seg._end,utf8.char(utf8.codepoint(_G.cjtw_wildkeys[s])),''))
 end
 if not env.decode or #s<3 or #s>100 or s:find('[^a-z]') then return end
 local rank=0
 for w,score,errors in env.decode(env.lexicon,s):gmatch('(%S+) (%-?%d+) (%d+)') do
  local e=tonumber(errors)
  if e==0 or (#s>=3 and e<=1+math.floor(#s/4)) then
   rank=rank+1
   local c=Candidate('cjtw',seg.start,seg._end,w,'')
   c.quality=rank==1 and 2 or -rank
   yield(c)
   if rank==15 then return end
  end
 end
end
return M
