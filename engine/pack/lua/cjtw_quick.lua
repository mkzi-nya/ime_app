local undo=utf8.char(0xe000)..'CJTW.undo.86'..utf8.char(0xe001)
local prefix=utf8.char(0xe000)..'CJTW.quick.'
local function repeat_text(ctx)
 local v=ctx.commit_history:latest_text()
 if v and v:sub(1,#prefix)==prefix then return ctx:get_property("quick_last") end
 if v==undo then return ctx:get_property('pre_undo') end
 return v
end
local function reset_page(ctx)
 ctx:set_property('cj_page','0')
 ctx:set_property('cj_anchor','0')
 ctx:set_property('cj_grid','')
end
local function process(key,env)
 local ctx=env.engine.context
 if key:release() or key:ctrl() or key:alt() or ctx:get_option('ascii_mode') then return 2 end
 local code=key.keycode
 if not ctx:is_composing() then
  local stamp=rime_api['get_user_data_dir']()..'/nya-reload'
  local reload=io.open(stamp,'r')
  if reload then reload:close();os.remove(stamp);ctx:set_property('nya_reload','1') end
  local f=io.open(rime_api['get_user_data_dir']()..'/cjtw.enabled','r')
  ctx:set_property('heom',f and '' or 'y')
  if f then f:close() end
 end
 local he=ctx:get_property('heom')=='y'
 if ctx.input=='.' and code==46 then
  ctx:clear();reset_page(ctx);env.engine:commit_text(utf8.char(0xe000)..'CJTW.dot'..utf8.char(0xe001));return 1
 end
 if not ctx:is_composing() and code==44 then
  env.engine:commit_text(utf8.char(0xe000)..'CJTW.comma'..utf8.char(0xe001));return 1
 end
 if ctx.input=='.' and code==32 then
  ctx:set_property('pre_undo',repeat_text(ctx) or '')
  ctx:clear();reset_page(ctx);env.engine:commit_text(undo);return 1
 end
 if he and ctx.input=='ok' and ((code>=97 and code<=122) or code==96) then
  ctx:clear()
  ctx:set_property('heom','ok')
  ctx:set_property('cj_page','0');ctx:set_property('cj_anchor','0');ctx:set_property('cj_grid','')
  ctx:push_input(string.char(code))
  return 1
 end
 if ctx:get_property('heom')=='ok' and code==0xff08 and #ctx.input==1 then
  ctx:clear();ctx:set_property('heom','y');ctx:set_property('cj_page','0');ctx:set_property('cj_anchor','0')
  ctx:push_input('ok');return 1
 end
 if he and (code==59 or code==46) and not ctx:is_composing() then
  ctx:set_property('cj_page','0');ctx:set_property('cj_grid','');ctx:set_property('cj_anchor','0')
  ctx:push_input('.');return 1
 end
 if ctx.input=='.' and code>=97 and code<=122 then
  local ch=string.char(code)
  ctx:clear();reset_page(ctx)
  env.engine:commit_text(prefix..ch)
  return 1
 end
 if he and code>=97 and code<=122 then
  if #ctx.input==4 and ctx:has_menu() then
   local first=ctx.composition:back():get_candidate_at(0)
   if first and (first.type=='heom' or first.type=='cjtw_wild') then ctx:select(0) end
  end
  reset_page(ctx)
  ctx:push_input(string.char(code))
  if #ctx.input==4 and ctx:has_menu() then
   local seg=ctx.composition:back()
   local first=seg:get_candidate_at(0)
   if first and first.type=='heom' and not seg:get_candidate_at(1) then ctx:select(0) end
  end
  return 1
 end
 if he and code==59 and ctx:has_menu() then code=44 end

 if he and code==32 and ctx:has_menu() then ctx:select(0);return 1 end
 if ctx:has_menu() and code>=48 and code<=57 then
  local pending=ctx:get_property('cj_index') or ''
  if pending=='0' then ctx:set_property('cj_index','x'..string.char(code));return 1 end
  if #pending==2 then
   ctx:set_property('cj_index','')
   local index=tonumber(pending:sub(2))*10+code-48
   if ctx.composition:back():get_candidate_at(index) then ctx:select(index) end
   return 1
  end
  if code==48 then ctx:set_property('cj_index','0');return 1 end
 end
 if ctx:get_property('cj_index')~='' then ctx:set_property('cj_index','') end
 if not ctx:is_composing() then ctx:set_property('cj_grid','') end
 if code==96 then
  if #ctx.input<(he and 4 or 5) and ctx.input~='.' then ctx:push_input('`') end
  return 1
 end
 if not he and ctx.input=='.' then
  if code==0xff08 or code==0xff1b then ctx:clear();return 1 end
  ctx:clear()
  env.engine:commit_text('。')
  if ch=='.' or ch==' ' or code==0xff0d then return 1 end
  return 2
 end
 if code~=44 and code~=46 then return 2 end
 if ctx:has_menu() then
  local index=code==44 and 1 or 2
  if ctx.composition:back():get_candidate_at(index) then ctx:select(index);return 1 end
  -- No candidate at this position: keep the composition intact.
  return 1
 end
 if code==46 and not ctx:is_composing() then ctx:push_input('.');return 1 end
 return 2
end
return process
