-- Run from the project root with a new empty temporary directory.
local dir=assert(arg[1])
rime_api={get_shared_data_dir=function()return 'engine/pack' end,
          get_user_data_dir=function()return dir end}
local filter=dofile('engine/pack/lua/cjtw_first.lua')
local callback
local ctx={commit_notifier={connect=function(_,f) callback=f end},
 get_option=function(self,k)return self[k]end,
 get_property=function(self,k)return self[k]end,
 get_commit_text=function(self)return self.word end}
local pairs={}
_G.cjtw_teach=function(k,w)if k=='@' then pairs[#pairs+1]=w end end
local env={engine={context=ctx}}
filter.init(env)
local function choose(session,key,word)
 local f=assert(io.open(dir..'/cjtw-session','w'))
 f:write(session);f:close()
 ctx.input=key;ctx.word=word;callback(ctx)
end
choose('one','jcbbr','窩')
choose('one','grtrtgno','喜歡')
choose('two','esp','泥')
assert(#pairs==1 and pairs[1]=='窩喜')
choose('-','hqidup','我想')
assert(not env.memory.hqidup)
ctx.incognito=true
choose('two','hqidup','我想')
ctx.incognito=false
ctx.heom='y'
choose('two','hqidup','我想')
ctx.heom=''
assert(not env.memory.hqidup and #pairs==1)
choose('two','jcbbrbbpeesp','窩愛泥')
local newenv={engine={context=ctx}}
filter.init(newenv)
assert(newenv.memory.jcbbrbbpeesp=='窩愛泥')
print('selection persistence, editor boundaries, and exclusions passed')
choose('two','jcbbrbbpeesp','窩愛泥')
choose('two','jcbbrbbpeesp','窩愛泥')
local restored={engine={context=ctx}}
filter.init(restored)
assert(restored.uses.jcbbrbbpeesp==3)
local f=assert(io.open(dir..'/cjtw-selected.tsv','a'))
f:write('jcbbrgrtrtgnovnfrtw\t窩喜歡妳喵\n')
f:close()
local old={engine={context=ctx}}
filter.init(old)
assert(old.uses.jcbbrgrtrtgnovnfrtw==1)
choose('two','jcbbrgrtrtgnovnfrtw','窩喜歡妳喵')
assert(old.uses.jcbbrgrtrtgnovnfrtw==2)
