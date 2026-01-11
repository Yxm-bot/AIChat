/**
 * @file chat_page.h
 * @brief AI Chat page HTML/CSS/JS with dual dropdown for provider and model selection
 */

#ifndef CHAT_PAGE_H
#define CHAT_PAGE_H

// Chat page HTML - integrated into main control page as page 3
#define CHAT_PAGE_SCRIPT \
"<div id='p3' class='page'>" \
"<div class='card'><h3><i class='icon'>&#128172;</i> AI Chat</h3>" \
"<div style='display:flex;align-items:center;gap:8px;margin-bottom:10px;flex-wrap:wrap'>" \
"<select id='provider-select' onchange='onProviderChange()' " \
"style='flex:1;min-width:100px;padding:10px;border-radius:6px;border:none;font-size:14px'>" \
"<option value='0'>通义千问</option>" \
"<option value='2'>DeepSeek</option>" \
"</select>" \
"<select id='model-select' " \
"style='flex:1;min-width:120px;padding:10px;border-radius:6px;border:none;font-size:14px'>" \
"<option value=''>Loading...</option>" \
"</select>" \
"<button class='btn btn-blue' onclick='doSwitch()' style='padding:10px 15px'>Switch</button>" \
"</div>" \
"<div id='chat-box' style='height:240px;overflow-y:auto;background:#0d1b2a;" \
"border-radius:8px;padding:10px;margin:10px 0'>" \
"<div id='msgs'></div></div>" \
"<div style='display:flex;gap:8px'>" \
"<input type='text' id='chat-input' placeholder='Type message...' " \
"style='flex:1;padding:12px;border-radius:8px;border:none' " \
"onkeypress='if(event.key==\"Enter\")sendMsg()'>" \
"<button class='btn btn-green' onclick='sendMsg()' style='width:70px;padding:12px'>Send</button>" \
"</div>" \
"<div id='chat-status' class='tip' style='margin-top:8px;min-height:40px'></div>" \
"<button class='btn btn-orange' onclick='clearChat()' style='margin-top:10px;padding:10px'>Clear History</button>" \
"</div></div>"

// Chat JavaScript functions
#define CHAT_PAGE_JS \
"var currentProvider=2;var currentModel='';" \
"function addMsg(role,text){" \
"var d=document.createElement('div');" \
"d.style.cssText='margin:8px 0;padding:10px;border-radius:8px;word-wrap:break-word;'+" \
"(role=='user'?'background:#0f8;color:#000;margin-left:20%':" \
"role=='ai'?'background:#16213e;margin-right:20%':" \
"role=='system'?'background:#4fc3f7;color:#000;text-align:center':" \
"'background:#f44;color:#fff');" \
"d.textContent=text;" \
"document.getElementById('msgs').appendChild(d);" \
"var box=document.getElementById('chat-box');" \
"box.scrollTop=box.scrollHeight;}" \
"function sendMsg(){" \
"var inp=document.getElementById('chat-input');" \
"var msg=inp.value.trim();" \
"if(!msg)return;" \
"addMsg('user',msg);" \
"inp.value='';" \
"setStatus('AI is thinking...');" \
"fetch('/api/chat',{" \
"method:'POST'," \
"headers:{'Content-Type':'application/json'}," \
"body:JSON.stringify({message:msg})" \
"})" \
".then(function(r){return r.json();})" \
".then(function(d){" \
"if(d.success){" \
"addMsg('ai',d.response);" \
"setStatus('Response received');" \
"}else{" \
"addMsg('error',d.error||'Request failed');" \
"setStatus('Error: '+(d.error||'Unknown'));}" \
"})" \
".catch(function(e){" \
"addMsg('error','Network error');" \
"setStatus('Connection failed');});}" \
"function setStatus(txt){" \
"document.getElementById('chat-status').textContent=txt;}" \
"function onProviderChange(){" \
"var sel=document.getElementById('provider-select');" \
"var newProvider=parseInt(sel.value);" \
"if(newProvider!==currentProvider){" \
"currentProvider=newProvider;" \
"loadModels();}}" \
"function loadModels(){" \
"var modelSel=document.getElementById('model-select');" \
"modelSel.innerHTML='<option value=\"\">Loading...</option>';" \
"fetch('/api/provider/models?provider='+currentProvider)" \
".then(function(r){return r.json();})" \
".then(function(d){" \
"modelSel.innerHTML='';" \
"if(d.models&&d.models.length>0){" \
"for(var i=0;i<d.models.length;i++){" \
"var opt=document.createElement('option');" \
"opt.value=d.models[i].id;" \
"opt.textContent=d.models[i].name;" \
"if(d.models[i].id===currentModel)opt.selected=true;" \
"modelSel.appendChild(opt);}" \
"if(!currentModel)currentModel=d.models[0].id;" \
"}else{" \
"modelSel.innerHTML='<option value=\"\">No models</option>';}" \
"})" \
".catch(function(e){" \
"modelSel.innerHTML='<option value=\"\">Load failed</option>';});}" \
"function doSwitch(){" \
"var providerSel=document.getElementById('provider-select');" \
"var modelSel=document.getElementById('model-select');" \
"var provider=parseInt(providerSel.value);" \
"var model=modelSel.value;" \
"if(!model){setStatus('Please select a model');return;}" \
"setStatus('Switching...');" \
"fetch('/api/provider/switch',{" \
"method:'POST'," \
"headers:{'Content-Type':'application/json'}," \
"body:JSON.stringify({provider:provider,model:model})" \
"})" \
".then(function(r){return r.json();})" \
".then(function(d){" \
"if(d.success){" \
"currentProvider=provider;" \
"currentModel=model;" \
"document.getElementById('msgs').innerHTML='';" \
"addMsg('system','Switched to: '+d.provider+' / '+d.model);" \
"setStatus('Using: '+d.provider+' / '+d.model);" \
"}else{" \
"setStatus('Switch failed: '+(d.error||'Unknown'));}" \
"})" \
".catch(function(e){setStatus('Switch failed');});}" \
"function clearChat(){" \
"if(!confirm('Clear chat history?'))return;" \
"fetch('/api/chat/clear',{method:'POST'})" \
".then(function(r){return r.json();})" \
".then(function(d){" \
"if(d.success){" \
"document.getElementById('msgs').innerHTML='';" \
"setStatus('History cleared');}" \
"});}" \
"function loadCurrentState(){" \
"fetch('/api/provider/current')" \
".then(function(r){return r.json();})" \
".then(function(d){" \
"currentProvider=d.provider;" \
"currentModel=d.model;" \
"document.getElementById('provider-select').value=d.provider;" \
"setStatus('Using: '+d.name+' / '+d.model);" \
"loadModels();" \
"});}" \
"function loadChat(){loadCurrentState();}"

#endif // CHAT_PAGE_H
