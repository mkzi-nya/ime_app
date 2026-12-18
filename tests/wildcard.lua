local m=dofile('engine/pack/lua/cjtw_first.lua')
rime_api={get_shared_data_dir=function()return 'engine/pack' end}
Candidate=function(kind,a,b,text) return {text=text} end
local ctx={heom='y',composition={back=function()return true end},get_property=function(self,k)return self[k] end}
local env={engine={context=ctx}}
local function query(k)
 ctx.input=k
 local result={}
 yield=function(c)result[#result+1]=c.text end
 m.func(nil,env)
 if k:find('`',1,true) then
  for _,v in ipairs(result) do assert(utf8.len(v)==1,k) end
 end
 return result
end
for _,k in ipairs({'`','``','```','````','qy`u','h``m','`e`m','hea`'}) do
 local t=query(k);print(k,#t)
 if k=='h``m' then assert(table.concat(t):find('鹤')) end
 if k=='hea`' then assert(table.concat(t):find('𨴢')) end
end
assert(query('hean')[1]=='河岸')
local docs=query('qyvu')
assert(#docs==9 and docs[1]=='群主' and utf8.len(docs[2])==1673)
assert(utf8.len(query('aabb')[1])==3572)
assert(query('oc')[1]=='」')
assert(query('oz')[1]=='「')
assert(query('ok')[1]=='也快')
for _,key in ipairs({'orq','osj','oxq','ostj'}) do assert(query(key)[1]==key) end
local run=dofile('engine/pack/lua/cjtw_quick.lua')
ctx.input='o'
function ctx:is_composing() return true end
function ctx:get_option() return false end
function ctx:set_property(k,v) self[k]=v end
function ctx:push_input(c) self.input=self.input..c end
function ctx:has_menu() error('two-key symbols must not be committed') end
local function no() return false end
assert(run({keycode=99,release=no,alt=no,ctrl=no},env)==1)
assert(ctx.input=='oc')
input=''
counters=function() return '20260101','12','100' end
assert(dofile('defaults/cmd/统计.lua')=='今日 12 字，累計 100 字')
