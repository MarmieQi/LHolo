// Real React lifecycle, with only the game runtime boundary replaced.
// This does not verify Gameface layout, focus, sound or native scene navigation.
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const React = require('react');
const renderer = require('react-test-renderer');
process.chdir(path.resolve(__dirname, '..'));
const listeners = new Set();
const events = [];
const errors = [];
const dropdownListeners = new Set();
const docListenersByType = new Map();
const frameCallbacks = new Map();
let nextFrameId = 0;
const context = {
  console: { ...console, error: (...args) => errors.push(args) },
  document: {
    querySelector(selector) {
      const rect = selector === '.lholo-menu' ? {width:800,height:600} : {width:1000,height:1000};
      return {getBoundingClientRect: () => rect};
    },
    addEventListener(name, listener) {
      dropdownListeners.add(listener);
      if (!docListenersByType.has(name)) docListenersByType.set(name, new Set());
      docListenersByType.get(name).add(listener);
    },
    removeEventListener(name, listener) {
      dropdownListeners.delete(listener);
      docListenersByType.get(name)?.delete(listener);
    },
  },
  // Gameface compatibility: no host-provided BigInt implementation.
  BigInt: undefined,
  window: {
    addEventListener() {},
    removeEventListener() {},
    requestAnimationFrame(callback) {
      const id = ++nextFrameId;
      frameCallbacks.set(id, callback);
      return id;
    },
    cancelAnimationFrame(id) { frameCallbacks.delete(id); },
    __LHoloOreUiRuntime: {
      React, Facet: {}, Shell: ({ component }) => React.createElement(component),
      Interactive: ({ onClick, className, disabled, children }) => React.createElement('button', { onClick, className, disabled }, children),
      Scroll: ({ children }) => React.createElement('native-scroll', null, children),
      Completion: () => null,
      ItemIcon: props => React.createElement('native-item-icon', props),
    },
    engine: {
      on(name, fn) { assert(['lholo:menu-entry', 'lholo:menu-labels', 'lholo:projection', 'lholo:materials', 'lholo:capture', 'lholo:world-selection', 'lholo:capture-blocks', 'lholo:transform', 'lholo:render', 'lholo:settings', 'lholo:tasks', 'lholo:preview', 'lholo:preview-custom-draft', 'lholo:write', 'lholo:map-art'].includes(name)); listeners.add({ name, fn }); },
      off(name, fn) { for (const item of listeners) if (item.name === name && item.fn === fn) listeners.delete(item); },
      trigger(...args) { events.push(args); },
    },
  },
};
const dispatchDocEvent = (name, event) => renderer.act(() => {
  for (const listener of [...(docListenersByType.get(name) || [])]) listener(event);
});
vm.createContext(context);
vm.runInContext(fs.readFileSync('dist/app.js', 'utf8'), context);
const labels = JSON.parse(fs.readFileSync('../src/i18n/lang/zh_CN.json', 'utf8'));
delete labels._meta;
let tree;
const inputMocks = new Map();
const cropStageEvents = new Map();
let cropStageBounds = {width: 512, height: 256};
const createNodeMock = element => {
  if (element.props.className === 'lholo-map-art-crop-stage'
      || element.props.className === 'lholo-map-art-crop-stage lholo-map-art-preview-stage') return {
    addEventListener(name, callback) { cropStageEvents.set(name, callback); },
    removeEventListener(name) { cropStageEvents.delete(name); },
    getBoundingClientRect() { return cropStageBounds; },
  };
  if (element.type !== 'input') return null;
  const label = element.props['data-narrate'];
  if (!inputMocks.has(label)) inputMocks.set(label, {
    value: element.props.value, listeners: new Map(), attributes: new Map(), focus() {}, blur() {},
    setAttribute(name, value) { this.attributes.set(name, value); },
    removeAttribute(name) { this.attributes.delete(name); },
    addEventListener(name, listener) { this.listeners.set(name, listener); },
    removeEventListener(name, listener) { if (this.listeners.get(name) === listener) this.listeners.delete(name); },
  });
  return inputMocks.get(label);
};
const mount = () => renderer.act(() => { tree = renderer.create(React.createElement(context.LHoloOreUi.App), {createNodeMock}); });
const receive = (payload, name = 'lholo:menu-labels') => renderer.act(() => { for (const item of listeners) if (item.name === name) item.fn(payload); });
const nodeText = node => typeof node === 'string' ? node : (node.children || []).map(nodeText).join('');
const click = label => renderer.act(() => {
  const button = tree.root.findAllByType('button').find(node => nodeText(node) === label);
  assert(button, `Missing button: ${label}`);
  button.props.onClick();
});
mount();
assert.equal(listeners.size, 12);
assert(events.some(args => args[0] === 'query:subscribe/lholo.menu.ready'));
receive('{"menu.close":false}');
assert(errors.length > 0);
receive(JSON.stringify(labels));
assert.equal(tree.root.findAllByType('native-scroll').length, 2);
assert.equal(tree.root.findAllByType('button').filter(node => node.props.className?.includes('lholo-navigation-item')).length, 9);
let taskState = {tasks:[{id:'castle',name:'城堡建造',selectedFileId:'roof',layers:[
  {id:'body',name:'主体.mcstructure',path:'D:\\投影\\主体.mcstructure',hidden:false,dimension:0},
  {id:'roof',name:'屋顶.litematic',path:'D:\\投影\\屋顶.litematic',hidden:false,dimension:0},
  {id:'detail',name:'装饰.mcstructure',path:'D:\\投影\\装饰.mcstructure',hidden:true,dimension:0}]}],
  currentTaskId:'castle',activeTaskId:'',revision:1,ack:0,accepted:false,loading:false,browsing:false,
  worldAvailable:true,writable:true,error:'',errorFileId:''};
const emitTasks = () => receive(JSON.stringify(taskState),'lholo:tasks');
emitTasks();
// World writing shares native task selection, but owns its request/status channel.
const navigationLabels = tree.root.findAllByType('button')
  .filter(node => node.props.className?.includes('lholo-navigation-item')).map(nodeText);
assert.equal(navigationLabels.indexOf(labels['page.createStructure']), navigationLabels.indexOf(labels['page.render']) + 1);
assert.equal(navigationLabels.indexOf(labels['page.writeWorld']), navigationLabels.indexOf(labels['page.createStructure']) + 1);
click(labels['page.writeWorld']);
const writeAction = () => tree.root.findAllByType('button').find(node => nodeText(node) === labels['page.writeWorld']
  && !node.props.className?.includes('lholo-navigation-item'));
assert(writeAction().props.disabled, 'Writing waits for the native capability snapshot');
const emitWrite = changes => receive(JSON.stringify({ack:0,worldRevision:4,busy:false,localAvailable:true,commandAvailable:true,mode:'local',targetName:'',skipAir:false,skipPlaced:false,progress:{active:false,canResume:false,done:0,total:0,failedSkipped:0,state:''},dimension:0,result:'',...changes}), 'lholo:write');
emitWrite({localAvailable:false});
assert.equal(nodeText(tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-trigger'))),
  labels['writeWorld.commandMode'], 'Remote worlds default to command mode');
renderer.act(() => tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-trigger')).props.onClick());
renderer.act(() => tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-option') && nodeText(node) === labels['writeWorld.localMode']).props.onClick());
assert(writeAction().props.disabled, 'Remote worlds cannot use local writing');
assert(nodeText(tree.root).includes(labels['writeWorld.noLocalWorld']));
assert(!nodeText(tree.root).includes(labels['writeWorld.loadTask']), 'Only the current blocking condition is displayed');
emitWrite({});
assert(nodeText(tree.root).includes(labels['writeWorld.loadTask']), 'A selected file in an inactive task needs loading, not reselection');
assert(!nodeText(tree.root).includes(labels['writeWorld.noSelection']), 'Do not show the generic combined selection warning');
taskState.activeTaskId = 'castle'; emitTasks(); emitWrite({});
assert(!writeAction().props.disabled, 'Active selected file can be written in a local world');
assert(!nodeText(tree.root).includes(labels['writeWorld.loadTask']));
renderer.act(() => tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-trigger')).props.onClick());
const commandMode = tree.root.findAllByType('button').find(node => nodeText(node) === labels['writeWorld.commandMode']);
assert(!commandMode.props.disabled, 'Command mode can be selected');
renderer.act(() => tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-option') && nodeText(node) === labels['writeWorld.localMode']).props.onClick());
const writeRequests = () => events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.write.intent');
const skipPlacedControl = () => tree.root.findAllByType('button').find(node => nodeText(node) === labels['writeWorld.skipPlaced']);
const skipAirControl = () => tree.root.findAllByType('button').find(node => nodeText(node) === labels['writeWorld.skipAir']);
assert(!skipAirControl().props.className.includes('is-checked'), 'Local air skipping defaults to off');
assert(!skipPlacedControl(), 'Placed-block skipping belongs to command mode only');
renderer.act(() => writeAction().props.onClick());
const writeRequest = JSON.parse(writeRequests().at(-1)[3].request);
assert.deepEqual(writeRequest, {id:1,revision:1,worldRevision:4,taskId:'castle',fileId:'roof',mode:'local',skipAir:false,skipPlaced:false});
assert(writeAction().props.disabled, 'Duplicate writes are blocked while awaiting acknowledgement');
emitWrite({ack:1,busy:true,targetName:'屋顶.litematic',progress:{active:true,canResume:true,done:1,total:4,failedSkipped:0,state:'writeWorld.commandWaiting'}});
assert(writeAction().props.disabled, 'Native execution keeps the action disabled');
assert(skipAirControl().props.disabled, 'The submitted air choice cannot change while writing');
assert(nodeText(tree.root).includes('已完成 1 / 4'), 'Local mode displays chunk progress');
assert(nodeText(tree.root).includes(labels['writeWorld.commandWaiting']), 'Local mode displays waiting-chunks state');
click(labels['writeWorld.commandContinue']);
assert.deepEqual(JSON.parse(writeRequests().at(-1)[3].request), {id:2,worldRevision:4,action:'resume'});
emitWrite({ack:2,busy:true,targetName:'屋顶.litematic',progress:{active:true,canResume:false,done:1,total:4,failedSkipped:0,state:'writeWorld.busy'}});
click(labels['page.createStructure']); click(labels['page.writeWorld']);
assert(writeAction().props.disabled, 'Changing pages preserves the in-flight write');
emitWrite({ack:1,result:'writeWorld.complete',progress:{active:false,canResume:false,done:4,total:4,failedSkipped:0,state:'writeWorld.complete'}});
assert(!writeAction().props.disabled && !nodeText(tree.root).includes(labels['writeWorld.complete']),
  'Late completion from a previous page instance is not displayed');
emitWrite({ack:2,busy:true,targetName:'屋顶.litematic',progress:{active:true,canResume:false,done:2,total:4,failedSkipped:0,state:'writeWorld.busy'}});
assert(nodeText(tree.root).includes(labels['writeWorld.commandCancel']), 'Active local job remains cancellable after re-entry');
click(labels['writeWorld.commandCancel']);
assert.deepEqual(JSON.parse(writeRequests().at(-1)[3].request), {id:3,worldRevision:4,action:'cancel'});
emitWrite({ack:3,targetName:'屋顶.litematic',progress:{active:false,canResume:false,done:2,total:4,failedSkipped:0,state:'writeWorld.cancelled'}});
assert(nodeText(tree.root).includes(labels['writeWorld.cancelled']), 'Local cancellation displays its receipt');
click(labels['writeWorld.skipAir']);
assert(skipAirControl().props.className.includes('is-checked'));
assert(nodeText(tree.root).includes(labels['writeWorld.descriptionSkipAir'].split('\n').at(-1)), 'Description reflects air skipping');
renderer.act(() => writeAction().props.onClick());
assert.equal(JSON.parse(writeRequests().at(-1)[3].request).skipAir, true, 'Checkbox choice is sent with this write only');
emitWrite({ack:4,result:'writeWorld.complete',progress:{active:false,canResume:false,done:4,total:4,failedSkipped:0,state:'writeWorld.complete'}});
assert(nodeText(tree.root).includes(labels['writeWorld.complete']), 'The current page displays its own completion');
taskState.tasks[0].selectedFileId = 'body'; emitTasks();
assert(!skipAirControl().props.className.includes('is-checked'), 'Changing files starts with air skipping off');
emitWrite({ack:4,result:'writeWorld.complete'});
assert(!nodeText(tree.root).includes(labels['writeWorld.complete']), 'Changing files clears the old result even when republished');
taskState.tasks[0].selectedFileId = 'roof'; emitTasks();
assert(!nodeText(tree.root).includes(labels['writeWorld.complete']), 'Returning to the old file does not restore its result');
renderer.act(() => writeAction().props.onClick());
emitWrite({ack:5,result:'writeWorld.failed'});
assert(nodeText(tree.root).includes(labels['writeWorld.failed']), 'The current operation can display a failure');
click(labels['writeWorld.skipAir']);
click(labels['page.createStructure']); click(labels['page.writeWorld']);
assert(!skipAirControl().props.className.includes('is-checked'), 'Leaving the page discards the air-skipping choice');
emitWrite({ack:5,result:'writeWorld.failed'});
assert(!nodeText(tree.root).includes(labels['writeWorld.failed']), 'Leaving the page destroys success and failure feedback');
renderer.act(() => writeAction().props.onClick());
emitWrite({ack:6,result:'writeWorld.complete'});
assert(nodeText(tree.root).includes(labels['writeWorld.complete']));
emitWrite({ack:6,worldRevision:5,result:'writeWorld.complete'});
assert(!nodeText(tree.root).includes(labels['writeWorld.complete']), 'A new world cannot inherit old feedback');
emitWrite({ack:6,dimension:1,result:'writeWorld.complete'});
assert(writeAction().props.disabled, 'Other-dimension file is disabled even before task reload publishes');
assert(nodeText(tree.root).includes(labels['writeWorld.otherDimension']), 'Dimension mismatch has a specific hint');
assert(!nodeText(tree.root).includes(labels['writeWorld.complete']), 'Changing dimensions discards the old receipt');
emitWrite({ack:6,dimension:null});
assert(writeAction().props.disabled, 'Missing player dimension cannot enable writing');
emitWrite({ack:6,dimension:0});
assert(!writeAction().props.disabled, 'Returning to the file dimension restores availability');
taskState.tasks[0].layers[1].dimension = null; emitTasks();
assert(writeAction().props.disabled, 'Unbound file cannot be written');
taskState.tasks[0].layers[1].dimension = 0; emitTasks();
assert(!writeAction().props.disabled, 'Bound file in the current dimension becomes available');

taskState.tasks[0].layers[1].hidden = true; emitTasks();
assert(writeAction().props.disabled, 'Hidden file cannot be written');
assert(nodeText(tree.root).includes(labels['writeWorld.showFile']), 'Hidden-file hint explains the specific required action');
taskState.tasks[0].layers[1].hidden = false;
emitTasks();
renderer.act(() => tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-trigger')).props.onClick());
click(labels['writeWorld.commandMode']);
assert(skipAirControl().props.className.includes('is-checked'), 'Command air skipping defaults to on');
assert(!skipPlacedControl().props.className.includes('is-checked'), 'Placed-block skipping defaults to off');
click(labels['writeWorld.skipPlaced']);
emitWrite({ack:6,localAvailable:false,commandAvailable:true});
assert(!writeAction().props.disabled, 'Remote worlds support command writing independently of the local executor');
renderer.act(() => writeAction().props.onClick());
const commandRequest = JSON.parse(writeRequests().at(-1)[3].request);
assert.equal(commandRequest.mode, 'commands');
assert(commandRequest.skipAir && commandRequest.skipPlaced, 'Both options are frozen in the command request');
const commandJob = {active:true,canResume:true,done:2,total:10,failedSkipped:1,state:'writeWorld.commandRetryLimit'};
emitWrite({ack:7,busy:true,mode:'commands',targetName:'屋顶.litematic',skipAir:true,skipPlaced:true,progress:commandJob});
assert(nodeText(tree.root).includes('已完成 2 / 10'));
assert(nodeText(tree.root).includes(labels['writeWorld.commandFailedSkipped'].replace('%llu', '1')), 'Syntax-skipped blocks are reported separately');
click(labels['writeWorld.commandContinue']);
assert.deepEqual(JSON.parse(writeRequests().at(-1)[3].request), {id:8,worldRevision:4,action:'resume'});
emitWrite({ack:8,busy:true,mode:'commands',targetName:'屋顶.litematic',skipAir:true,skipPlaced:true,progress:{...commandJob,canResume:false,state:'writeWorld.commandRunning'}});
click(labels['page.createStructure']); click(labels['page.writeWorld']);
assert(nodeText(tree.root).includes(labels['writeWorld.commandCancel']), 'An active command job remains controllable after page re-entry');
assert(skipAirControl().props.className.includes('is-checked'), 'Active jobs show their frozen air choice after page re-entry');
assert(skipPlacedControl().props.disabled && skipPlacedControl().props.className.includes('is-checked'), 'Active jobs retain the frozen placed-block option');
click(labels['writeWorld.commandCancel']);
assert.deepEqual(JSON.parse(writeRequests().at(-1)[3].request), {id:9,worldRevision:4,action:'cancel'});
emitWrite({ack:9,mode:'commands',targetName:'屋顶.litematic',progress:{...commandJob,active:false,canResume:false,state:'writeWorld.commandCancelled'}});
assert(nodeText(tree.root).includes(labels['writeWorld.commandCancelled']));
assert.equal(nodeText(tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-trigger'))),
  labels['writeWorld.commandMode'], 'Cancellation after page re-entry preserves the adopted command mode');
assert(skipPlacedControl().props.className.includes('is-checked') && skipAirControl().props.className.includes('is-checked'),
  'Cancelling retains the current page options instead of reverting to defaults');
click(labels['page.createStructure']); click(labels['page.writeWorld']);
renderer.act(() => tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-select-trigger')).props.onClick());
click(labels['writeWorld.commandMode']);
assert(!skipPlacedControl().props.className.includes('is-checked') && skipAirControl().props.className.includes('is-checked'),
  'New page instances restore the command defaults without persistence');
taskState.activeTaskId = ''; emitTasks();
click(labels['tasks.nav']);
receive(JSON.stringify({ack:0,accepted:false,error:''}), 'lholo:preview');
const previewButtons = () => tree.root.findAllByType('button').filter(node => nodeText(node) === labels['preview.open']);
assert.equal(previewButtons().length, 3, 'Every file has its own preview entry, including hidden files');
const previewEventStart = events.length;
renderer.act(() => previewButtons()[0].props.onClick());
const previewEvent = events.slice(previewEventStart).find(e => e[0] === 'facet:request' && e[1] === 'lholo.preview.intent');
const previewRequest = JSON.parse(previewEvent[3].request);
assert.deepEqual(previewRequest, {id:1,revision:1,taskId:'castle',fileId:'body',frame:[0.8,0.6]});
assert.equal(taskState.tasks[0].selectedFileId,'roof','Preview does not change the build target');
assert(previewButtons().every(node => node.props.disabled), 'Prevent duplicate preview requests');
receive(JSON.stringify({ack:previewRequest.id,accepted:false,error:'preview rejected'}), 'lholo:preview');
assert(nodeText(tree.root).includes('preview rejected'));
assert(previewButtons().every(node => !node.props.disabled), 'Native rejection permits retry');
taskState.worldAvailable = false; emitTasks();
assert(previewButtons().every(node => node.props.disabled), 'Native preview needs an active world');
taskState.worldAvailable = true; emitTasks();
click(labels['tasks.nav']);
assert(nodeText(tree.root).includes(labels['tasks.layers']));
assert(nodeText(tree.root).includes(labels['tasks.currentSelection'] + ':'));
assert.equal(tree.root.findByProps({className:'lholo-selected-file-label'}).children.join(''),
  labels['tasks.currentSelection'] + ':', 'Task label and colon share a single text node');
assert.equal(nodeText(tree.root.findByProps({className:'lholo-selected-file-name'})), '屋顶.litematic',
  'Selected-file heading has no order number or parentheses');
assert(nodeText(tree.root).includes('主体.mcstructure'));
assert(nodeText(tree.root).includes('屋顶.litematic'));
assert(nodeText(tree.root).includes('装饰.mcstructure'));
assert(nodeText(tree.root).includes(labels['tasks.create']));
assert(nodeText(tree.root).includes(labels['tasks.rename']));
assert(nodeText(tree.root).includes(labels['tasks.delete']));
taskState.error = '不支持的文件格式，请选择 .mcstructure 或 .litematic';
taskState.errorFileId = 'roof'; emitTasks();
let taskError = tree.root.findByProps({className:'lholo-muted lholo-task-error'});
assert.deepEqual(taskError.findByProps({className:'lholo-task-error-heading'}).children,
  [labels['tasks.error'] + ': 屋顶.litematic'], 'Error heading keeps punctuation with filename');
assert.deepEqual(taskError.findByProps({className:'lholo-task-error-message'}).children,
  [taskState.error], 'Error reason starts in its own text block');
taskState.errorFileId = ''; emitTasks();
taskError = tree.root.findByProps({className:'lholo-muted lholo-task-error'});
assert.deepEqual(taskError.findByProps({className:'lholo-task-error-heading'}).children,
  [labels['tasks.error'] + ':'], 'Storage error label keeps its punctuation');
assert.deepEqual(taskError.findByProps({className:'lholo-task-error-message'}).children,
  [taskState.error], 'Storage error reason also has its own line');
taskState.error = ''; emitTasks();
click(labels['tasks.hide']);
const taskIntent = JSON.parse(events.filter(e => e[0]==='facet:request' && e[1]==='lholo.tasks.intent').at(-1)[3].request);
assert.equal(taskIntent.action,'visible');assert.equal(taskIntent.fileId,'body');assert.equal(taskIntent.revision,1);
assert(!taskState.tasks[0].layers[0].hidden,'Task UI waits for native state');
taskState.tasks[0].layers[0].hidden=true;taskState.ack=taskIntent.id;taskState.revision++;taskState.accepted=true;emitTasks();
assert.equal(tree.root.findByProps({ 'data-narrate': labels['tasks.path'] }).props.value, 'D:\\投影\\屋顶.litematic',
  'Changing visibility does not select another file');
click(labels['tasks.rename']);
assert(nodeText(tree.root).includes(labels['tasks.renameTitle']));
const beforeImeRequests = events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.tasks.intent').length;
const nameInput = () => tree.root.findByProps({'data-narrate': labels['tasks.name']});
const nameMock = inputMocks.get(labels['tasks.name']);
renderer.act(() => nameMock.listeners.get('compositionstart')());
renderer.act(() => nameInput().props.onKeyDown({key:'Enter',keyCode:13,nativeEvent:{isComposing:true}}));
assert(nodeText(tree.root).includes(labels['tasks.renameTitle']), 'IME candidate Enter keeps task dialog open');
assert.equal(events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.tasks.intent').length, beforeImeRequests);
renderer.act(() => nameMock.listeners.get('compositionend')());
renderer.act(() => nameInput().props.onKeyDown({key:'Enter',keyCode:229,nativeEvent:{}}));
assert(nodeText(tree.root).includes(labels['tasks.renameTitle']), 'IME compatibility key cannot submit');
click(labels['tasks.cancel']);
assert(!nodeText(tree.root).includes(labels['tasks.renameTitle']));
const taskRequests = () => events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.tasks.intent');
const taskActionButton = () => tree.root.findAllByType('button').filter(node =>
  [labels['tasks.activate'], labels['tasks.close']].includes(nodeText(node)));
const acknowledgeTaskAction = changes => {
  taskState.ack = JSON.parse(taskRequests().at(-1)[3].request).id;
  taskState.revision++; Object.assign(taskState, changes); emitTasks();
};
assert.equal(taskActionButton().length, 1, 'Loading and closing share one action button');
assert.equal(nodeText(taskActionButton()[0]), labels['tasks.activate']);
click(labels['tasks.activate']);
assert.equal(JSON.parse(taskRequests().at(-1)[3].request).action, 'activate');
assert(taskActionButton()[0].props.disabled, 'The combined action prevents duplicate requests');
acknowledgeTaskAction({loading:true,activeTaskId:''});
assert.equal(taskActionButton().length, 1);
assert.equal(nodeText(taskActionButton()[0]), labels['tasks.close'], 'First load can be cancelled before an active task is published');
assert(!taskActionButton()[0].props.disabled, 'Native loading does not disable cancellation');
click(labels['tasks.close']);
assert.equal(JSON.parse(taskRequests().at(-1)[3].request).action, 'close');
assert(taskActionButton()[0].props.disabled);
acknowledgeTaskAction({loading:false,activeTaskId:''});
assert.equal(nodeText(taskActionButton()[0]), labels['tasks.activate'], 'Closing restores the load action');
click(labels['tasks.activate']);
acknowledgeTaskAction({loading:false,activeTaskId:taskState.currentTaskId});
assert.equal(nodeText(taskActionButton()[0]), labels['tasks.close'], 'Loaded task displays the close action');
click(labels['tasks.close']);
acknowledgeTaskAction({loading:false,activeTaskId:''});
taskState.activeTaskId = 'another-task'; emitTasks();
assert.equal(nodeText(taskActionButton()[0]), labels['tasks.activate'], 'A different active task does not turn the selected task action into close');
taskState.activeTaskId = ''; taskState.worldAvailable = false; emitTasks();
assert(taskActionButton()[0].props.disabled, 'Loading still requires a world');
taskState.worldAvailable = true; emitTasks();
const pathInput = () => tree.root.findByProps({'data-narrate': labels['tasks.path']});
const editTaskPath = value => renderer.act(() => {
  const input = inputMocks.get(labels['tasks.path']);
  input.value = value; input.listeners.get('input')();
});
const beforeLongPath = taskRequests().length;
editTaskPath('中'.repeat(11000));
renderer.act(() => pathInput().props.onBlur());
assert.equal(taskRequests().length, beforeLongPath, 'oversized UTF-8 value never enters native transport');
assert(nodeText(tree.root).includes(labels['tasks.requestTooLarge']), 'oversized request has localized feedback');
editTaskPath('D:\\' + '中'.repeat(2000) + '.mcstructure');
renderer.act(() => pathInput().props.onBlur());
assert.equal(taskRequests().length, beforeLongPath + 1, 'rejected request does not leave the page waiting');
const longPathIntent = JSON.parse(taskRequests().at(-1)[3].request);
assert(Buffer.byteLength(taskRequests().at(-1)[3].request, 'utf8') > 4096, 'regression reaches beyond old facet limit');
taskState.ack=longPathIntent.id;taskState.revision++;emitTasks();
assert(!nodeText(tree.root).includes(labels['tasks.requestTooLarge']));
const beforeDeleteRequests = taskRequests().length;
click(labels['tasks.delete']);
assert.equal(nodeText(tree.root.findByProps({className:'lholo-modal-title'})), labels['tasks.delete']);
assert(nodeText(tree.root).includes(labels['tasks.deleteTaskPrompt'].replace('%s','城堡建造')));
assert.equal(tree.root.findByProps({className:'lholo-modal'}).findAllByType('input').length, 0);
assert.equal(taskRequests().length, beforeDeleteRequests, 'Opening delete confirmation does not delete the task');
click(labels['tasks.cancel']);
assert.equal(taskRequests().length, beforeDeleteRequests, 'Cancel preserves the task');
click(labels['tasks.removeFile']);
assert(nodeText(tree.root).includes(labels['tasks.removeFilePrompt'].replace('%s','主体.mcstructure')));
renderer.act(() => tree.root.findByProps({className:'lholo-modal-backdrop'}).props.onClick());
assert.equal(taskRequests().length, beforeDeleteRequests, 'Closing the backdrop preserves the file');
click(labels['tasks.removeFile']);
assert.equal(taskRequests().length, beforeDeleteRequests, 'File removal also waits for confirmation');
click(labels['tasks.confirm']);
const removeFileIntent = JSON.parse(taskRequests().at(-1)[3].request);
assert.equal(removeFileIntent.action,'removeFile');assert.equal(removeFileIntent.taskId,'castle');assert.equal(removeFileIntent.fileId,'body');
taskState.tasks[0].layers=taskState.tasks[0].layers.filter(f=>f.id!=='body');
taskState.ack=removeFileIntent.id;taskState.revision++;emitTasks();
assert(!nodeText(tree.root).includes('主体.mcstructure'));
click(labels['tasks.delete']);click(labels['tasks.confirm']);
const deleteTaskIntent = JSON.parse(taskRequests().at(-1)[3].request);
assert.equal(deleteTaskIntent.action,'delete');assert.equal(deleteTaskIntent.taskId,'castle');
assert.equal(taskRequests().length, beforeDeleteRequests+2, 'Only the two confirmed deletions send native requests');
taskState.tasks=[];taskState.currentTaskId='';taskState.ack=deleteTaskIntent.id;taskState.revision++;emitTasks();
assert(nodeText(tree.root).includes(labels['tasks.emptyTasks']));
click(labels['page.transform']);
assert(!nodeText(tree.root).includes('城堡建造'));
click(labels['page.render']);
assert(!nodeText(tree.root).includes('屋顶.litematic'));
click(labels['tasks.nav']);
assert.equal(tree.root.findAllByType('native-scroll').length, 2);
assert(!tree.root.findAllByType('button').some(node => nodeText(node) === labels['page.projection']), 'Legacy projection navigation removed');
const buttonByLabel = label => tree.root.findAllByType('button').find(node => nodeText(node) === label);
const projectionState = (changes = {}) => receive(JSON.stringify({
  worldAvailable:true,loading:false,hasProjection:false,...changes,
}), 'lholo:projection');
projectionState();
assert.equal(buttonByLabel(labels['material.listTitle']).props.disabled, true, 'Materials require an active task file');
const selectedTaskPath = String.raw`D:\蓝图 文件夹\房屋.mcstructure`;
taskState.tasks=[{id:'materials-task',name:'材料任务',selectedFileId:'materials-file',layers:[
  {id:'materials-file',name:'房屋.mcstructure',path:selectedTaskPath,hidden:false,dimension:0}]}];
taskState.currentTaskId=taskState.activeTaskId='materials-task';taskState.revision++;emitTasks();
projectionState({hasProjection:true});
assert.equal(buttonByLabel(labels['material.listTitle']).props.disabled, false);
receive('{"worldAvailable":true,"loading":"invalid","hasProjection":false}', 'lholo:projection');
assert.equal(buttonByLabel(labels['material.listTitle']).props.disabled, false, 'Invalid context cannot replace native state');
const beforeMaterials = events.length;
click(labels['material.listTitle']);
assert.equal(events.at(-1)[0], 'query:subscribe/lholo.materials.request', 'Opening materials modal requests native material snapshot');
assert.equal(events.length, beforeMaterials + 1);
const materialModal = tree.root.findByProps({ className: 'lholo-material-modal' });
assert(nodeText(materialModal).includes('房屋.mcstructure'), 'Task materials identify the selected file');
assert.equal(materialModal.findByProps({className:'lholo-selected-file-label'}).children.join(''),
  labels['tasks.currentSelection'] + ':', 'Materials reuse the compact label with attached colon');

assert(nodeText(materialModal).includes(labels['material.loading']), 'Pending snapshot shows calculation hint');
assert(!nodeText(materialModal).includes(labels['hint.noPlaceableMaterials']));
receive(JSON.stringify({ready: true, progressReady: true, scope: 'all', items: []}), 'lholo:materials');
assert(nodeText(materialModal).includes(labels['hint.noPlaceableMaterials']), 'Completed empty snapshot shows empty hint');
receive(JSON.stringify({
  ready: true,
  progressReady: false,
  progressScanning: false,
  scope: 'all',
  items: [
    { displayName: '石头', typeName: 'minecraft:stone', iconId: 'minecraft:stone', iconData: {id: 7, bag: '{}'}, count: 128, missing: 0, available: 64 },
  ],
}), 'lholo:materials');
assert(!nodeText(materialModal).includes(labels['material.scanningProgress']), 'Hidden/non-scanning state omits scanning hint');
receive(JSON.stringify({
  ready: true,
  progressReady: false,
  progressScanning: true,
  scope: 'all',
  items: [
    { displayName: '石头', typeName: 'minecraft:stone', iconId: 'minecraft:stone', iconData: {id: 7, bag: '{}'}, count: 128, missing: 0, available: 64 },
  ],
}), 'lholo:materials');
assert(nodeText(materialModal).includes(labels['material.scanningProgress']), 'Scanning state shows progress hint');
receive(JSON.stringify({
  ready: true,
  progressReady: true,
  scope: 'all',
  items: [
    { displayName: '石头', typeName: 'minecraft:stone', iconId: 'minecraft:stone', iconData: {id: 7, bag: '{}'}, count: 128, missing: 80, available: 64 },
    { displayName: '橡木木板', typeName: 'minecraft:oak_planks', iconId: 'oak_planks', count: 96, missing: 0, available: 12 },
    { displayName: '玻璃', typeName: 'minecraft:glass', iconId: 'glass', count: 48, missing: 48, available: 64 },
    { displayName: '圆石楼梯', typeName: 'minecraft:stone_stairs', iconId: 'stone_stairs', count: 32, missing: 10, available: 0 },
    { displayName: '橡木原木', typeName: 'minecraft:oak_log', iconId: 'oak_log', count: 24, missing: 0, available: 0 },
    { displayName: '', nameKey: 'material.water', typeName: 'minecraft:water', iconId: 'minecraft:water', count: 16, missing: 4, available: null },
    { displayName: '灯笼', typeName: 'minecraft:lantern', iconId: 'lantern', count: 8, missing: 8, available: 8 },
  ],
}), 'lholo:materials');
receive('{"ready":"bad","progressReady":true,"scope":"all","items":[]}', 'lholo:materials');
receive('{"ready":true,"progressReady":true,"scope":"all","items":[{"displayName":"bad","typeName":"minecraft:stone","count":-1,"missing":0,"available":0}]}', 'lholo:materials');
const scopeTrigger = materialModal.findAllByType('button').find(node => nodeText(node) === labels['material.scopeAll']);
renderer.act(() => scopeTrigger.props.onClick());
const renderScopeOption = materialModal.findAllByType('button').find(node => nodeText(node) === labels['material.scopeRenderRange']);
renderer.act(() => renderScopeOption.props.onClick());
assert.equal(events.at(-1)[0], 'query:subscribe/lholo.materials.request-render', 'Selecting render range requests render-range materials');
const materialModalText = nodeText(materialModal);
assert(materialModalText.includes(labels['label.materialSummary'].replace('%llu', '352').replace('%zu', '7')));
assert(materialModalText.includes(labels['material.summaryMissing'].replace('%llu', '150')));
assert(materialModalText.includes(labels['column.item']));
assert(materialModalText.includes(labels['column.total']));
assert(materialModalText.includes(labels['column.missing']));
assert(materialModalText.includes(labels['column.available']));
assert(materialModalText.includes('minecraft:stone'));
assert.equal(materialModal.findAllByType('native-item-icon').length, 7,
  'All materials including liquids use native icons');
assert.equal(materialModal.findAllByType('native-item-icon')[0].props.itemId, 'minecraft:stone');
assert.equal(materialModal.findAllByType('native-item-icon')[0].props.iconData.id, 7,
  'Material thumbnail data reaches the native adapter');
assert(materialModalText.includes(labels['material.water']));
const hideCompletedCheckbox = materialModal.findAllByType('button').find(node => nodeText(node) === labels['material.hideCompleted']);
renderer.act(() => hideCompletedCheckbox.props.onClick());
assert.equal(materialModal.findAllByProps({ className: 'lholo-material-table-row' }).length, 5,
  'Hide completed filters out zero-missing rows');
renderer.act(() => hideCompletedCheckbox.props.onClick());
assert.equal(materialModal.findAllByType('native-item-icon').length, 7);
const totalHeader = materialModal.findAllByType('button').find(node => nodeText(node) === labels['column.total']);
assert.equal(totalHeader.findAllByProps({ className: 'lholo-material-sort-icon is-desc' }).length, 1, 'Default sort is total descending');
renderer.act(() => totalHeader.props.onClick());
assert.equal(totalHeader.findAllByProps({ className: 'lholo-material-sort-icon is-asc' }).length, 1, 'Clicking active header toggles ascending');
const missingHeader = materialModal.findAllByType('button').find(node => nodeText(node) === labels['column.missing']);
renderer.act(() => missingHeader.props.onClick());
assert.equal(missingHeader.findAllByProps({ className: 'lholo-material-sort-icon is-desc' }).length, 1, 'Clicking missing header sorts descending');
const expandButton = materialModal.findAllByType('button').find(node => node.props.className?.includes('lholo-close-button') && nodeText(node) === '');
assert(expandButton, 'Material modal header includes expand toggle button');
renderer.act(() => expandButton.props.onClick());
assert(materialModal.props.className.includes('is-expanded'), 'Expand button toggles expanded material modal');
assert.equal(materialModal.findAllByProps({ className: 'lholo-material-filter-card' }).length, 0, 'Expanded view hides filter card');
assert.equal(materialModal.findAllByProps({ className: 'lholo-material-summary' }).length, 0, 'Expanded view hides summary line');
renderer.act(() => expandButton.props.onClick());
assert(!materialModal.props.className.includes('is-expanded'), 'Clicking expand button again restores default modal');
assert.equal(materialModal.findAllByProps({ className: 'lholo-material-filter-card' }).length, 1, 'Restored view shows filter card');
renderer.act(() => materialModal.findAllByType('button').find(node => nodeText(node) === labels['button.close']).props.onClick());
assert.equal(tree.root.findAllByProps({ className: 'lholo-material-modal' }).length, 0, 'Close button dismisses material modal');


click(labels['tasks.nav']);
// Capture drafts live for the whole menu, and only native acknowledgements
// commit player coordinates, world resets and export outcomes.
click(labels['page.createStructure']);
const captureState = (changes = {}) => receive(JSON.stringify({
  revision: 0, ack: 0,
  worldAvailable: true, singleplayerAvailable: false, busy: false, status: labels['captureStatus.needTwoPoints'], error: '',
  capture: {active:false,ready:false,selectionLoaded:false,done:0,total:0,phase:''}, ...changes,
  draft: {mode: 'client', first: null, second: null, includeEntities: false, ...(changes.draft || {})},
}), 'lholo:world-selection');
const customCaptureState = (changes = {}) => receive(JSON.stringify({
  ack: 0, worldAvailable: true, busy: false, customStatus: '', maxCustomCells: 2147483647, maxRequestBytes: 262144, error: '', ...changes,
}), 'lholo:capture');
const lastCustomCapture = () => JSON.parse(events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.capture.intent').at(-1)[3].request);
customCaptureState();
assert.equal(buttonByLabel(labels['capture.start']).props.disabled, true);
captureState({worldAvailable: false});
assert.equal(buttonByLabel(labels['button.clearSelection']).props.disabled, true);
captureState();
const playerButtons = () => tree.root.findAllByType('button').filter(n => nodeText(n) === labels['button.usePlayerPosition']);
renderer.act(() => playerButtons()[0].props.onClick());
const captureEvents = () => events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.world-selection.intent');
const lastCapture = () => JSON.parse(captureEvents().at(-1)[3].request);
assert.equal(lastCapture().action, 'first');
assert.equal(lastCapture().draft.first, null);
const beforeRepeatCapture = events.length;
renderer.act(() => playerButtons()[0].props.onClick());
assert.equal(events.length, beforeRepeatCapture, 'Capture duplicate blocked before acknowledgement');
const firstCapturePoint = {x: -12, y: 63, z: 8};
captureState({revision: 1, ack: 1, draft: {first: firstCapturePoint, second: null, includeEntities: false}});
const inputs = () => tree.root.findAllByType('input');
assert.equal(inputs().length, 2, 'One coordinate field per point');
assert.equal(inputs()[0].props.value, '-12 63 8');
const editCoordinate = (index, value) => renderer.act(() => {
  const input = inputMocks.get(inputs()[index].props['data-narrate']);
  input.value = value;
  assert(input.listeners.has('input'), 'Real DOM input handler is attached');
  input.listeners.get('input')();
});
assert.equal(buttonByLabel(labels['oreui.applySelection']), undefined, 'No extra Apply Selection button');
const beforePartial = captureEvents().length;
editCoordinate(1, '2 64');
assert.equal(captureEvents().length, beforePartial, 'Incomplete point does not send invalid coordinates');
click(labels['capture.tabCustom']);
assert.equal(inputs().length, 3, 'Layer editor stays closed until adding or editing a layer');
const fillSection = tree.root.findByProps({className: 'lholo-custom-section'});
assert.equal(nodeText(fillSection.findByProps({className: 'lholo-hud-title'})), '填充');
assert.equal(labels['capture.unfilledLayersAir'], '其余未设置的层以空气填充');
assert(nodeText(fillSection).endsWith(labels['capture.unfilledLayersAir']), 'The air-fill note follows the layer list');
editCoordinate(0, '32');
editCoordinate(1, '0');
editCoordinate(2, '16');
assert.equal(buttonByLabel(labels['button.exportMcstructure']).props.disabled, true);
click(labels['capture.tabWorld']);
assert.equal(inputs()[1].props.value, '2 64', 'Tab navigation preserves the world selection draft');
assert.equal(captureEvents().length, beforePartial, 'Tab navigation does not send capture intents');
assert.equal(buttonByLabel(labels['capture.start']).props.disabled, true);
editCoordinate(1, ' 2.9  64.75 -10.99 ');
assert.equal(lastCapture().action, 'apply', 'Valid coordinates synchronize automatically');
assert.equal(lastCapture().id, 2);
assert.deepEqual(lastCapture().draft.second, {x: 2, y: 64, z: -10});
renderer.act(() => inputs()[1].props.onBlur());
assert.equal(inputs()[1].props.value, '2 64 -10', 'Leaving the field displays the truncated coordinates');
assert.equal(inputs()[1].props.disabled, false, 'Typing remains enabled during automatic synchronization');
editCoordinate(1, '2 64 11'); editCoordinate(1, '2 64 12');
assert.equal(tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-checkbox')), undefined, 'Client mode hides includeEntities checkbox');
assert.equal(lastCapture().id, 2, 'Edits coalesce behind the in-flight request');
click(labels['page.render']); click(labels['page.createStructure']);
assert.equal(inputs()[1].props.value, '2 64 12', 'Page navigation preserves coordinate edits');
const completeDraft = {first: firstCapturePoint, second: {x: 2, y: 64, z: 12}, includeEntities: false};
captureState({revision: 2, ack: 2, draft: {...completeDraft, second: {...completeDraft.second, z: -10}}, status: labels['captureStatus.selectionReady']});
assert.equal(lastCapture().id, 3, 'Latest edit is sent after the prior acknowledgement');
assert.equal(inputs()[1].props.value, '2 64 12', 'Older acknowledgement cannot overwrite coordinate text');
assert.equal(lastCapture().draft.second.z, 12, 'Coalesced request carries the newest coordinate');
captureState({revision: 3, ack: 3, draft: completeDraft, status: labels['captureStatus.selectionReady']});
const afterSync = captureEvents().length;
captureState({revision: 3, ack: 3, draft: completeDraft});
assert.equal(captureEvents().length, afterSync, 'Unchanged snapshot does not loop');
assert(JSON.stringify(tree.toJSON()).includes('15 × 2 × 5'), 'Inclusive selection dimensions');
assert(JSON.stringify(tree.toJSON()).includes('150'), 'Selection volume');
captureState({revision: 3, ack: 3, draft: completeDraft,
  capture: {active:false,ready:false,selectionLoaded:true,done:0,total:0,phase:''}});
assert.equal(buttonByLabel(labels['capture.save']).props.disabled, false, 'Loaded selection can be saved immediately');
captureState({revision: 3, ack: 3, draft: completeDraft});
click(labels['capture.start']);
assert.equal(lastCapture().action, 'start');
assert.equal(lastCapture().mode, 'client');
assert.equal(lastCapture().revision, 3);
assert.equal(buttonByLabel(labels['capture.start']).props.disabled, true);
captureState({revision: 3, ack: 4, draft: completeDraft, busy: true,
  capture: {active:true,ready:false,selectionLoaded:false,done:1,total:2,phase:labels['captureStatus.waitingChunks']}});
assert(JSON.stringify(tree.toJSON()).includes('已采集 1 / 2 区块'));
assert(!JSON.stringify(tree.toJSON()).includes(labels['hint.captureReturnToGame']),
  'Client capture does not show singleplayer return-to-game hint');
assert.equal(buttonByLabel(labels['capture.save']), undefined, 'Active capture offers cancellation instead of save');
captureState({revision: 4, ack: 4, singleplayerAvailable: true, draft: {...completeDraft, mode: 'singleplayer'}, busy: true,
  capture: {active:true,ready:false,selectionLoaded:false,done:0,total:2,phase:labels['captureStatus.collecting']}});
assert(JSON.stringify(tree.toJSON()).includes(`${labels['captureStatus.collecting']} · ${labels['hint.captureReturnToGame']}`),
  'Active singleplayer capture appends return-to-game hint inline with status');
assert(tree.root.findAllByType('button').find(node => node.props.className?.includes('lholo-checkbox')),
  'Singleplayer mode shows includeEntities checkbox');
click(labels['capture.cancel']);
assert.deepEqual(lastCapture(), {action:'cancel'});
captureState({revision: 5, ack: 4, draft: completeDraft}); // Cancel retains selection.
assert.equal(inputs()[0].props.value, '-12 63 8');
assert.equal(buttonByLabel(labels['capture.start']).props.disabled, false);
captureState({revision: 3, ack: 4, draft: completeDraft,
  capture: {active:false,ready:true,selectionLoaded:false,done:2,total:2,phase:labels['captureStatus.readyToSave']}});
assert.equal(buttonByLabel(labels['capture.start']), undefined);
click(labels['capture.save']);
assert.equal(lastCapture().action, 'save', 'Completed buffer saves even if source chunks are no longer loaded');
captureState({revision: 3, ack: 5, draft: completeDraft, status: labels['captureStatus.exported']});
assert(JSON.stringify(tree.toJSON()).includes(labels['captureStatus.exported']));
receive('{"draft":{"first":{"x":1.5}},"ack":6}', 'lholo:world-selection');
assert.equal(inputs()[0].props.value, '-12 63 8', 'Invalid capture snapshot ignored');
const beforeInvalid = captureEvents().length;
editCoordinate(0, '2147483648 63 -13');
assert.equal(buttonByLabel(labels['capture.start']).props.disabled, true, 'Int32 overflow blocked');
editCoordinate(0, '-');
assert.equal(captureEvents().length, beforeInvalid, 'Invalid text retains last native point');
assert.equal(playerButtons()[0].props.disabled, false, 'Player position can replace invalid text like the old menu');
click(labels['button.clearSelection']);
assert.equal(lastCapture().action, 'clear', 'Invalid local fields can be cleared');
captureState({revision: 4, ack: 6});
assert.equal(inputs()[0].props.value, '');
captureState({revision: 5, ack: 6, worldAvailable: false});
assert.equal(playerButtons()[0].props.disabled, true);
// Reproduce the two player-position buttons independently, then exercise
// the largest int32 spans without relying on the Node host's BigInt runtime.
captureState({revision: 5, ack: 6});
renderer.act(() => playerButtons()[0].props.onClick());
captureState({revision: 6, ack: 7, draft: {first: firstCapturePoint, second: null, includeEntities: false}});
renderer.act(() => playerButtons()[1].props.onClick());
assert.equal(lastCapture().action, 'second');
captureState({revision: 7, ack: 8, draft: {first: firstCapturePoint, second: {x: -12, y: 63, z: 8}, includeEntities: false}});
assert(JSON.stringify(tree.toJSON()).includes('1 × 1 × 1'), 'Second recorded point renders without BigInt');
captureState({revision: 8, ack: 8, draft: {
  first: {x: -2147483648, y: -2147483648, z: -2147483648},
  second: {x: 2147483647, y: 2147483647, z: 2147483647}, includeEntities: false,
}});
assert(JSON.stringify(tree.toJSON()).includes('79228162514264337593543950336'), 'Large volume remains exact without BigInt');
click(labels['mapArt.tab']);
const mapArtFacet = 'lholo.map-art.intent';
const mapArtIntent = () => events.filter(args => args[0] === 'facet:request' && args[1] === mapArtFacet).at(-1)?.[3].request;
const mapArtState = (changes = {}) => receive(JSON.stringify({
  busy: false, mapsX: 1, mapsZ: 1, mapGridLimit: 8, dither: 3, resample: 1, mode: 0, maxHeight: 128, heightRange: [3, 320], palette: [
    {rgb: 0x0a2bc0, block: 'minecraft:blue_concrete', name: '蓝色混凝土', disabled: false, blocks: [
      {id: 'minecraft:blue_concrete', name: '蓝色混凝土'},
      {id: 'minecraft:blue_wool', name: '蓝色羊毛'},
    ]},
    {rgb: 0x00bb32, block: 'minecraft:emerald_block', name: '绿宝石块', disabled: false, blocks: [
      {id: 'minecraft:emerald_block', name: '绿宝石块'},
    ]},
  ], source: null, imageName: '', previewUrl: '', status: '', ...changes,
}), 'lholo:map-art');
assert.equal(mapArtIntent(), 'refresh');
mapArtState();
assert(nodeText(tree.root).includes(labels['mapArt.emptyImage']));
click(labels['mapArt.mode2d']);
assert(!buttonByLabel(labels['mapArt.mode3d']).props.disabled);
click(labels['mapArt.mode2d']);
assert.equal(mapArtIntent(), 'refresh');
assert.equal(buttonByLabel(labels['mapArt.open']).props.disabled, false);
assert.equal(buttonByLabel(labels['mapArt.export']).props.disabled, true);
mapArtState({palette: [], status: 'mapArt.noColors'});
assert.equal(buttonByLabel(labels['mapArt.open']).props.disabled, true);
mapArtState();
click(labels['mapArt.showPalette'].replace('%s', '2'));
assert.equal(tree.root.findByProps({className: 'lholo-material-modal lholo-map-art-palette-modal'}).props.role, 'dialog');
assert(tree.root.findAllByType('div').some(node => nodeText(node) === '#0A2BC0'));
assert(tree.root.findAllByType('div').some(node => nodeText(node) === '蓝色混凝土'));
assert(tree.root.findAllByProps({itemId: 'minecraft:blue_concrete'}).length > 0);
assert.equal(nodeText(tree.root.findByProps({className: 'lholo-map-art-badge'})), '2');
renderer.act(() => tree.root.findAllByProps({className: 'lholo-map-art-color is-selectable'})[0].props.onClick());
assert.equal(tree.root.findByProps({className: 'lholo-modal lholo-map-art-block-modal'}).props.role, 'dialog');
click(labels['mapArt.disableColor']);
assert(nodeText(tree.root).includes(labels['mapArt.disableColorPrompt'].replace('%s', '蓝色混凝土')));
click(labels['tasks.confirm']);
assert.equal(mapArtIntent(), `toggle:${0x0a2bc0}`);
click('蓝色羊毛');
assert.equal(mapArtIntent(), `block:${0x0a2bc0}:minecraft:blue_wool`);
assert.equal(tree.root.findAllByProps({className: 'lholo-modal lholo-map-art-block-modal'}).length, 0);
mapArtState({palette: [
  {rgb: 0x0a2bc0, block: 'minecraft:blue_wool', name: '蓝色羊毛', disabled: true, blocks: [
    {id: 'minecraft:blue_concrete', name: '蓝色混凝土'},
    {id: 'minecraft:blue_wool', name: '蓝色羊毛'},
  ]},
  {rgb: 0x00bb32, block: 'minecraft:emerald_block', name: '绿宝石块', disabled: false, blocks: [
    {id: 'minecraft:emerald_block', name: '绿宝石块'},
  ]},
]});
assert(nodeText(tree.root).includes('共 2 种颜色，已启用 1 种，已禁用 1 种'));
renderer.act(() => tree.root.findAllByProps({className: 'lholo-map-art-color is-selectable'})[0].props.onClick());
click(labels['mapArt.enableColor']);
assert.equal(mapArtIntent(), `toggle:${0x0a2bc0}`, 'Enabling a disabled color does not require confirmation');
renderer.act(() => tree.root.findByProps({className: 'lholo-modal lholo-map-art-block-modal'})
  .findByProps({className: 'lholo-close-button'}).props.onClick());
click(labels['mapArt.enableAll']);
click(labels['tasks.confirm']);
assert.equal(mapArtIntent(), 'enableAll');
click(labels['mapArt.resetPalette']);
click(labels['tasks.confirm']);
assert.equal(mapArtIntent(), 'resetPalette');
mapArtState();
renderer.act(() => tree.root.findByProps({className: 'lholo-material-modal lholo-map-art-palette-modal'})
  .findByProps({className: 'lholo-close-button'}).props.onClick());
assert.equal(tree.root.findAllByProps({className: 'lholo-material-modal lholo-map-art-palette-modal'}).length, 0);
click(labels['mapArt.open']);
assert.equal(mapArtIntent(), 'open');
const mapArtSource = {url: 'ui://./hbui/lholo-map-art-source-1.png', width: 1000, height: 2000, mapsX: 1, mapsZ: 1};
mapArtState({source: mapArtSource});
assert.equal(buttonByLabel(labels['mapArt.open']).props.disabled, true);
assert.equal(buttonByLabel(labels['mapArt.export']).props.disabled, true);
assert.equal(tree.root.findByProps({className: 'lholo-modal lholo-map-art-crop-modal'}).props.role, 'dialog');
assert.equal(tree.root.findByType('img').props.src, mapArtSource.url);
const sourceStyle = () => tree.root.findByProps({className: 'lholo-map-art-source'}).props.style;
const frameStyle = () => tree.root.findByProps({className: 'lholo-map-art-crop-frame'}).props.style;
const initialImgTop = parseFloat(sourceStyle().top);
const initialImgWidth = parseFloat(sourceStyle().width);
renderer.act(() => cropStageEvents.get('mousedown')({button: 0, clientX: 256, clientY: 128, preventDefault() {}}));
assert.equal(buttonByLabel(labels['mapArt.useCrop']).props.disabled, true);
dispatchDocEvent('mousemove', {clientX: 256, clientY: 328});
assert(parseFloat(sourceStyle().top) > initialImgTop, 'Dragging moves background image');
dispatchDocEvent('mouseup', {clientX: 256, clientY: 328});
assert.equal(mapArtIntent(), 'open', 'Dragging only updates the local selection');
click(labels['mapArt.useCrop']);
assert.equal(mapArtIntent(), 'crop:0:0:1000:1000:1:1');
mapArtState({imageName: 'color.png'});
assert.equal(tree.root.findAllByType('img').length, 0);
assert(nodeText(tree.root).includes('color.png'));
click(labels['mapArt.export']);
assert.equal(mapArtIntent(), 'export');
click(labels['mapArt.recrop']);
assert.equal(mapArtIntent(), 'recrop');
const previouslyCropped = {...mapArtSource, initialCrop: {x: 0, y: 0, width: 1000, height: 1000}};
mapArtState({imageName: 'color.png', source: previouslyCropped});
const recropModal = tree.root.findByProps({className: 'lholo-modal lholo-map-art-crop-modal'});
assert(!nodeText(recropModal).includes('color.png'));
click(labels['mapArt.useCrop']);
assert.equal(mapArtIntent(), 'crop:0:0:1000:1000:1:1');
mapArtState({imageName: 'color.png'});
mapArtState({imageName: 'color.png', source: {...mapArtSource, url: 'ui://./hbui/lholo-map-art-source-5.png'}});
renderer.act(() => cropStageEvents.get('wheel')({deltaY: -100, clientX: 256, clientY: 128, preventDefault() {}}));
assert(parseFloat(sourceStyle().width) > initialImgWidth, 'Wheel up zooms background image in');
renderer.act(() => cropStageEvents.get('wheel')({deltaY: 100, clientX: 256, clientY: 128, preventDefault() {}}));
assert.equal(Math.round(parseFloat(sourceStyle().width)), Math.round(initialImgWidth), 'Wheel down zooms background image back out');
renderer.act(() => cropStageEvents.get('mousedown')({
  button: 0, clientX: 300, clientY: 128,
  target: {className: 'lholo-map-art-handle lholo-map-art-handle-edge lholo-map-art-handle-e'},
  preventDefault() {},
}));
dispatchDocEvent('mousemove', {clientX: 250, clientY: 128});
assert(parseFloat(frameStyle().width) < parseFloat(sourceStyle().width), 'Edge handle shrinks frame while dragging');
dispatchDocEvent('mouseup', {clientX: 250, clientY: 128});
assert(parseFloat(sourceStyle().width) > initialImgWidth, 'Releasing edge resize fits selection into frame');
click(labels['button.cancel']);
assert.equal(mapArtIntent(), 'cancelCrop');
mapArtState({imageName: 'color.png'});
assert.equal(buttonByLabel(labels['mapArt.export']).props.disabled, false);
const photoSource = {...mapArtSource, url: 'ui://./hbui/lholo-map-art-source-2.png', width: 3072, height: 4096};
cropStageBounds = {width: 0, height: 0};
mapArtState({source: photoSource});
assert(buttonByLabel(labels['mapArt.useCrop']).props.disabled);
assert.equal(tree.root.findAllByType('img').length, 0);
const advanceFrame = () => renderer.act(() => {
  const callbacks = [...frameCallbacks.values()];
  frameCallbacks.clear();
  for (const callback of callbacks) callback();
});
advanceFrame();
assert.equal(frameCallbacks.size, 1, 'Keep waiting while the crop canvas has no layout');
cropStageBounds = {width: 512, height: 256};
advanceFrame();
assert.equal(frameCallbacks.size, 0);
assert.equal(tree.root.findByType('img').props.src, photoSource.url);
assert(parseFloat(frameStyle().width) > 0);
assert.equal(buttonByLabel(labels['mapArt.useCrop']).props.disabled, false);
click(labels['mapArt.useCrop']);
assert.equal(mapArtIntent(), 'crop:0:512:3072:3072:1:1');
mapArtState({imageName: 'photo.jpg'});
cropStageBounds = {width: 0, height: 0};
mapArtState({source: {...photoSource, url: 'ui://./hbui/lholo-map-art-source-3.png'}});
assert.equal(frameCallbacks.size, 1);
click(labels['button.cancel']);
mapArtState({imageName: 'photo.jpg'});
assert.equal(frameCallbacks.size, 0, 'Closing the crop dialog cancels the layout measurement');
renderer.act(() => tree.root.findAllByType('button').filter(b => b.props.className?.includes('lholo-stepper-button'))[1].props.onClick());
assert.equal(mapArtIntent(), 'size:2:1');
mapArtState({imageName: 'color.png', source: {...previouslyCropped, mapsX: 2}});
cropStageBounds = {width: 512, height: 256};
advanceFrame();
assert.equal(tree.root.findAllByProps({className: 'lholo-map-art-crop-grid-v'}).length, 1);
click(labels['mapArt.useCrop']);
assert.equal(mapArtIntent(), 'crop:0:250:1000:500:2:1');
mapArtState({mapsX: 2, mapsZ: 1, imageName: 'color.png', previewUrl: 'ui://./hbui/lholo-map-art-preview-1.png'});
assert.equal(buttonByLabel(labels['mapArt.mapPreview']).props.disabled, false);
click(labels['mapArt.mapPreview']);
assert.equal(tree.root.findByProps({className: 'lholo-modal lholo-map-art-crop-modal lholo-map-art-preview-modal'}).props.role, 'dialog');
assert.equal(tree.root.findByProps({className: 'lholo-map-art-preview-image'}).props.src, 'ui://./hbui/lholo-map-art-preview-1.png');
assert.equal(tree.root.findAllByProps({className: 'lholo-map-art-crop-grid-v'}).length, 0);
click(labels['mapArt.previewGrid']);
assert.equal(tree.root.findAllByProps({className: 'lholo-map-art-crop-grid-v'}).length, 1);
renderer.act(() => tree.root.findByProps({className: 'lholo-modal lholo-map-art-crop-modal lholo-map-art-preview-modal'})
  .findByProps({className: 'lholo-close-button'}).props.onClick());
assert.equal(tree.root.findAllByProps({className: 'lholo-modal lholo-map-art-crop-modal lholo-map-art-preview-modal'}).length, 0);
assert(!buttonByLabel(labels['preview.open']));
click(labels['mapArt.ditherDbs']);
click(labels['mapArt.ditherFloydSteinberg']);
assert.equal(mapArtIntent(), 'dither:1');
click(labels['mapArt.resamplePerceptual']);
click(labels['mapArt.resampleArea']);
assert.equal(mapArtIntent(), 'resample:0');
assert(nodeText(tree.root).includes(labels['mapArt.ditherDbsHint']));
renderer.act(() => tree.root.findAllByProps({className: 'lholo-map-art-help-btn'})[0].props.onClick());
assert.equal(tree.root.findByProps({className: 'lholo-modal lholo-map-art-info-modal'}).props.role, 'dialog');
assert(nodeText(tree.root).includes(labels['mapArt.ditherDbsHint']));
renderer.act(() => tree.root.findByProps({className: 'lholo-modal lholo-map-art-info-modal'})
  .findByProps({className: 'lholo-close-button'}).props.onClick());
assert.equal(tree.root.findAllByProps({className: 'lholo-modal lholo-map-art-info-modal'}).length, 0);
click(labels['mapArt.mode2d']);
click(labels['mapArt.mode3d']);
assert.equal(mapArtIntent(), 'mode:1');
mapArtState({mapsX: 2, imageName: 'color.png', previewUrl: 'original.png', source: previouslyCropped});
assert.equal(tree.root.findByType('img').props.src, mapArtSource.url);
click(labels['button.cancel']);
assert.equal(mapArtIntent(), 'cancelCrop');
mapArtState({mapsX: 2, imageName: 'color.png', previewUrl: 'original.png'});
assert.equal(buttonByLabel(labels['mapArt.mode2d']).props.disabled, false);
click(labels['mapArt.mode2d']);
click(labels['mapArt.mode3d']);
assert.equal(mapArtIntent(), 'mode:1');
const stairPalette = [
  {rgb: 0x0a2bc0, shades: [0x08239d, 0x0a2bc0, 0x0c32df], block: 'minecraft:blue_concrete', name: '蓝色混凝土', disabled: false, blocks: [
    {id: 'minecraft:blue_concrete', name: '蓝色混凝土'},
    {id: 'minecraft:blue_wool', name: '蓝色羊毛'},
  ]},
  {rgb: 0x00bb32, shades: [0x009929, 0x00bb32, 0x00d93a], block: 'minecraft:emerald_block', name: '绿宝石块', disabled: false, blocks: [
    {id: 'minecraft:emerald_block', name: '绿宝石块'},
  ]},
];
const stairState = (changes = {}) => mapArtState({mode: 1, palette: stairPalette, ...changes});
stairState({imageName: 'color.png', previewUrl: 'stairs.png'});
assert.equal(buttonByLabel(labels['mapArt.recrop']).props.disabled, false);
stairState();
assert(nodeText(tree.root).includes(labels['mapArt.maxHeight']));
assert(buttonByLabel(labels['mapArt.ditherDbs']));
assert.equal(inputs()[0].props.value, '128');
editCoordinate(0, '321');
renderer.act(() => inputs()[0].props.onBlur());
assert.equal(mapArtIntent(), 'mode:1');
assert.equal(inputs()[0].props.value, '128');
editCoordinate(0, '320');
renderer.act(() => inputs()[0].props.onBlur());
assert.equal(mapArtIntent(), 'height:320');
stairState({maxHeight: 320});
click(labels['mapArt.ditherDbs']);
click(labels['mapArt.ditherAtkinson']);
assert.equal(mapArtIntent(), 'dither:2');
click(labels['mapArt.stairPalette'].replace('%s', '6'));
assert.equal(tree.root.findAllByProps({className: 'lholo-map-art-swatch is-stair'}).length, 2);
assert.equal(tree.root.findAllByProps({className: 'lholo-map-art-swatch-shade'}).length, 6);
assert(buttonByLabel(labels['mapArt.resetPalette']));
renderer.act(() => tree.root.findAllByProps({className: 'lholo-map-art-color is-selectable'})[0].props.onClick());
assert.equal(tree.root.findByProps({className: 'lholo-modal lholo-map-art-block-modal'}).props.role, 'dialog');
click(labels['mapArt.disableColor']);
click(labels['tasks.confirm']);
assert.equal(mapArtIntent(), `toggle:${0x0a2bc0}`);
click('蓝色羊毛');
assert.equal(mapArtIntent(), `block:${0x0a2bc0}:minecraft:blue_wool`);
renderer.act(() => tree.root.findByProps({className: 'lholo-material-modal lholo-map-art-palette-modal'})
  .findByProps({className: 'lholo-close-button'}).props.onClick());
const mapSizeButtons = root => root.findAllByType('button').filter(button => button.props.className?.includes('lholo-stepper-button'));
stairState({maxHeight: 320, heightRange: [3, 320], mapsX: 8, mapsZ: 8});
assert(mapSizeButtons(tree.root)[1].props.disabled, 'The 3D limit is enforced by the size control');
stairState({maxHeight: 257});
renderer.act(() => mapSizeButtons(tree.root)[1].props.onClick());
assert.equal(mapArtIntent(), 'size:2:1');
stairState({maxHeight: 257, mapsX: 2});
click(labels['mapArt.open']);
assert.equal(mapArtIntent(), 'open');
stairState({maxHeight: 257, mapsX: 2, source: {...mapArtSource, mapsX: 2, url: 'ui://./hbui/lholo-map-art-source-4.png'}});
const stairCrop = tree.root.findByProps({className: 'lholo-modal lholo-map-art-crop-modal'});
renderer.act(() => mapSizeButtons(stairCrop)[3].props.onClick());
assert.equal(stairCrop.findAllByProps({className: 'lholo-map-art-crop-grid-v'}).length, 1);
assert.equal(stairCrop.findAllByProps({className: 'lholo-map-art-crop-grid-h'}).length, 1);
click(labels['mapArt.useCrop']);
assert.equal(mapArtIntent(), 'crop:146:646:707:707:2:2');
stairState({maxHeight: 257, mapsX: 2, mapsZ: 2, busy: true, imageName: 'color.png', previewUrl: 'old.png'});
assert(buttonByLabel(labels['mapArt.export']).props.disabled);
stairState({maxHeight: 257, mapsX: 2, mapsZ: 2, imageName: 'color.png', previewUrl: 'stairs.png'});
assert(!buttonByLabel(labels['mapArt.mapPreview']).props.disabled);
click(labels['mapArt.export']);
assert.equal(mapArtIntent(), 'export');
click(labels['capture.tabCustom']);
assert.equal([...listeners].filter(listener => listener.name === 'lholo:map-art').length, 1);
customCaptureState({worldAvailable: false});
captureState({revision: 9, ack: 8, worldAvailable: true, busy: true});
editCoordinate(0, '32');
editCoordinate(1, '16');
editCoordinate(2, '24');
assert(JSON.stringify(tree.toJSON()).includes('尺寸：32 × 16 × 24'));
assert(JSON.stringify(tree.toJSON()).includes('方块总数：12288'));
click(labels['button.exportMcstructure']);
assert.deepEqual(lastCustomCapture(), {action: 'exportCustom', size: {x: 32, y: 16, z: 24}, layers: [], id: 1});
customCaptureState({ack: 1, worldAvailable: false, customStatus: labels['captureStatus.exported']});
assert(JSON.stringify(tree.toJSON()).includes(labels['captureStatus.exported']));
editCoordinate(1, '24');
receive(JSON.stringify([
  {id: 'minecraft:mossy_stone_bricks', name: '苔石砖'},
  {id: 'minecraft:stone_bricks', name: '石砖'},
]), 'lholo:capture-blocks');
click(labels['capture.addLayer']);
assert.equal(inputs().length, 2, 'The layer editor replaces the parent page');
const searchEntry = tree.root.findByProps({className: 'lholo-autocomplete-entry'});
assert.equal(nodeText(searchEntry.findByProps({className: 'lholo-settings-note lholo-autocomplete-hint'})), labels['capture.searchBlock']);
assert(!inputMocks.get(inputs()[1].props['data-narrate']).attributes.has('placeholder'));
assert.equal(buttonByLabel(labels['button.exportMcstructure']), undefined);
assert.equal(inputs()[0].props.value, '1', 'Adding starts at the first unconfigured layer');
assert.equal(nodeText(tree.root.findByProps({className: 'lholo-settings-note lholo-custom-layer-hint'})), '(例如 1 或 1-20)');
editCoordinate(0, '1-25');
assert(tree.root.findAllByProps({className: 'lholo-settings-note'})
  .some(note => nodeText(note) === labels['capture.invalidLayer']));
editCoordinate(0, '1-20');
editCoordinate(1, '石砖');
const blockOptions = () => tree.root.findByProps({className: 'lholo-select-options lholo-autocomplete-options'}).findAllByType('button');
assert.equal(nodeText(blockOptions()[0]), '石砖(minecraft:stone_bricks)');
assert.deepEqual(blockOptions()[0].findByProps({className: 'lholo-button-label lholo-autocomplete-option-text'}).children,
  ['石砖(minecraft:stone_bricks)']);
const pressSearchKey = (key, isComposing = false) => renderer.act(() => inputs()[1].props.onKeyDown({
  key, nativeEvent: {isComposing}, preventDefault() {}, stopPropagation() {},
}));
pressSearchKey('Enter', true);
assert.equal(blockOptions().length, 2, 'IME confirmation leaves choices open');
pressSearchKey('ArrowDown');
pressSearchKey('Enter');
const blockField = tree.root.findByProps({className: 'lholo-autocomplete-field'});
const blockInput = blockField.findByType('button');
assert.equal(blockInput.findByType('native-item-icon').props.itemId, 'minecraft:mossy_stone_bricks');
assert.equal(blockInput.findByType('input').props.value, '苔石砖');
assert.deepEqual(blockField.findByProps({className: 'lholo-autocomplete-measure has-icon'}).children, ['苔石砖']);
click(labels['capture.saveLayer']);
const layerRows = () => tree.root.findAllByProps({className: 'lholo-file-row lholo-custom-layer-row'});
assert.equal(layerRows().length, 1);
assert(nodeText(layerRows()[0]).includes('第 1-20 层'));
assert.equal(inputs().length, 3, 'Saving closes the layer editor');
click(labels['capture.addLayer']);
assert.equal(inputs()[0].props.value, '21', 'Add layer advances past the saved range');
editCoordinate(1, 'stone_bricks');
pressSearchKey('Enter');
editCoordinate(0, '20-21');
assert(buttonByLabel(labels['capture.saveLayer']).props.disabled, 'Adding cannot overlap the last layer of a saved range');
editCoordinate(0, '23-22');
assert(buttonByLabel(labels['capture.saveLayer']).props.disabled, 'Reversed ranges cannot be saved');
editCoordinate(0, '22');
click(labels['capture.saveLayer']);
assert.equal(layerRows().length, 2);
renderer.act(() => layerRows()[0].findAllByType('button')[0].props.onClick());
assert.equal(inputs()[0].props.value, '1-20', 'Editing restores both endpoints');
assert.equal(buttonByLabel(labels['capture.saveLayer']).props.disabled, false, 'An edit may keep its own range');
click(labels['button.back']);
renderer.act(() => layerRows()[1].findAllByType('button')[0].props.onClick());
assert.equal(inputs()[0].props.value, '22');
assert.equal(inputs()[1].props.value, '石砖');
editCoordinate(0, '23');
click(labels['button.back']);
assert.equal(layerRows().length, 2);
assert(nodeText(layerRows()[1]).includes('第 22 层'), 'Back leaves the saved layer intact');
assert.equal(inputs()[0].props.value, '32', 'Back preserves the parent dimensions');
renderer.act(() => layerRows()[1].findAllByType('button')[0].props.onClick());
editCoordinate(0, '21');
click(labels['capture.saveLayer']);
editCoordinate(1, '19');
assert.equal(buttonByLabel(labels['button.exportMcstructure']).props.disabled, true, 'Shrinking across a filled range blocks export');
editCoordinate(1, '24');
click(labels['button.exportMcstructure']);
assert.deepEqual(lastCustomCapture(), {action: 'exportCustom', size: {x: 32, y: 24, z: 24},
  layers: [{y: 0, endY: 19, block: 'minecraft:mossy_stone_bricks'}, {y: 20, endY: 20, block: 'minecraft:stone_bricks'}],
  id: 2});
customCaptureState({ack: 2, worldAvailable: false});
click(labels['capture.removeLayer']);
assert.equal(layerRows().length, 1);
click(labels['tasks.nav']);
assert(events.every(args => ['query:subscribe/lholo.menu.ready', 'query:subscribe/lholo.menu.close',
  'query:subscribe/lholo.materials.request', 'query:subscribe/lholo.materials.request-render', 'query:subscribe/lholo.materials.close', 'query:subscribe/lholo.capture.blocks', 'facet:discard', 'facet:request'].includes(args[0])));
// Transform migration is frontend only: exact old controls, no game commands.
const beforeTransform = events.length;
let transformState = {values: {rotation: 0, mirror: 0, x: 0, y: 0, z: 0}, context: 8, ack: 0, accepted: false};
const receiveTransform = () => receive(JSON.stringify(transformState), 'lholo:transform');
const transformRequests = () => events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.transform.intent');
const ackTransform = () => {
  const edit = JSON.parse(transformRequests().at(-1)[3].request);
  assert.equal(edit.expected, transformState.values[edit.field]);
  assert.equal(edit.context, transformState.context);
  transformState = {...transformState, values: {...transformState.values, [edit.field]: edit.value}, ack: edit.id, accepted: true};
  receiveTransform();
};
receiveTransform();
click(labels['page.transform']);
const selectNodes = () => tree.root.findAll(node => typeof node.type === 'string'
  && node.props.className?.split(' ').includes('lholo-select'));
assert.equal(selectNodes().length, 2);
assert.equal(tree.root.findAllByProps({className: 'lholo-stepper'}).length, 3);
const transformInputs = () => tree.root.findAllByType('input');
const selectTrigger = index => selectNodes()[index].findAllByType('button')[0];
renderer.act(() => selectTrigger(0).props.onClick());
assert.equal(dropdownListeners.size, 2, 'Open dropdown listens for outside click and Escape');
assert.deepEqual(tree.root.findByProps({className: 'lholo-select-options'}).findAllByType('button').map(nodeText), ['0°','90°','180°','270°']);
click('90°');
assert.equal(dropdownListeners.size, 0, 'Dropdown subscriptions clean up after choosing');
assert.equal(nodeText(selectTrigger(0)), '90°');
assert.equal(selectTrigger(0).findAllByType('svg').length, 1);
renderer.act(() => selectTrigger(1).props.onClick());
assert.deepEqual(tree.root.findByProps({className: 'lholo-select-options'}).findAllByType('button').map(nodeText), [labels['combo.mirrorNone'],'X','Z']);
click('Z');
assert.equal(nodeText(selectTrigger(1)), 'Z');
const step = (axisIndex, label) => renderer.act(() => tree.root.findAllByProps({className: 'lholo-stepper'})[axisIndex]
  .findAllByType('button').find(button => nodeText(button) === label).props.onClick());
step(0, '+'); step(1, '-');
assert.equal(transformInputs()[0].props.value, '1');
assert.equal(transformInputs()[1].props.value, '-1');
const typeTransform = (axisIndex, value) => renderer.act(() => {
  const input = inputMocks.get(transformInputs()[axisIndex].props['data-narrate']);
  input.value = value; input.listeners.get('input')();
});
const blurTransform = axisIndex => renderer.act(() => transformInputs()[axisIndex].props.onBlur());
typeTransform(2, '-57'); blurTransform(2);
assert.equal(transformInputs()[2].props.value, '-57');
typeTransform(0, '2147483648'); blurTransform(0); step(0, '+');
assert.equal(transformInputs()[0].props.value, '2147483647', 'Positive int32 boundary clamps without wrapping');
typeTransform(1, '-2147483649'); blurTransform(1); step(1, '-');
assert.equal(transformInputs()[1].props.value, '-2147483648', 'Negative int32 boundary clamps without wrapping');
typeTransform(2, '-'); blurTransform(2);
assert.equal(transformInputs()[2].props.value, '-57', 'Incomplete text restores last valid value on blur');
click(labels['tasks.nav']); click(labels['page.transform']);
assert.equal(nodeText(selectTrigger(0)), '90°', 'Transform draft survives page navigation');
assert.equal(nodeText(selectTrigger(1)), 'Z');
assert.equal(transformInputs()[2].props.value, '-57');
assert.equal(buttonByLabel(labels['oreui.applySelection']), undefined, 'No added Apply button');
assert(events.length > beforeTransform, 'Transform edits send typed native intents');
// Rapid edits coalesce behind one in-flight field; old ack preserves newer input.
assert.equal(transformRequests().length, 1);
for (let i = 0; i < 5; ++i) ackTransform();
assert.deepEqual(transformState.values, {rotation: 1, mirror: 2, x: 2147483647, y: -2147483648, z: -57});
const countBeforeExternal = transformRequests().length;
transformState = {...transformState, values: {...transformState.values, x: 12}};
receiveTransform();
assert.equal(transformInputs()[0].props.value, '12', 'Native hotkey changes update clean fields');
assert.equal(transformRequests().length, countBeforeExternal, 'Native updates do not echo edits');
step(0, '+'); step(0, '+');
ackTransform();
assert.equal(transformInputs()[0].props.value, '14', 'Ack of first click preserves second click');
ackTransform();
step(2, '+');
transformState = {...transformState, context: 9, values: {rotation: 0, mirror: 0, x: 0, y: 0, z: 0}};
receiveTransform();
assert.equal(transformInputs()[2].props.value, '0', 'New projection discards old local edits');
step(0, '+');
const rejected = JSON.parse(transformRequests().at(-1)[3].request);
transformState = {...transformState, ack: rejected.id, accepted: false, values: {...transformState.values, x: 22}};
receiveTransform();
assert.equal(transformInputs()[0].props.value, '22', 'Conflict reconciles to native state');
// Reverted unsent fields must stop being drafts, so later external changes win.
step(0, '+'); step(1, '+'); step(1, '-'); ackTransform();
const noEcho = transformRequests().length;
transformState = {...transformState, values: {...transformState.values, y: 19}};
receiveTransform();
assert.equal(transformInputs()[1].props.value, '19');
assert.equal(transformRequests().length, noEcho, 'Reverted queued field does not overwrite later native change');
step(0, '+'); step(0, '-');
receiveTransform(); // force/metadata publication before the first edit was applied
ackTransform();
assert.equal(transformInputs()[0].props.value, '23', 'Unacknowledged echo preserves the user revert');
ackTransform();
assert.equal(transformState.values.x, 23, 'Revert is sent after the first edit finishes');
const beforeNoopTransform = transformRequests().length;
typeTransform(0, '23'); blurTransform(0);
transformState = {...transformState, values: {...transformState.values, x: 55}}; receiveTransform();
assert.equal(transformInputs()[0].props.value, '55', 'Unchanged text cannot become a stale draft');
assert.equal(transformRequests().length, beforeNoopTransform);
renderer.act(() => selectTrigger(0).props.onClick());
click(labels['tasks.nav']);
assert.equal(dropdownListeners.size, 0, 'Leaving transform cleans dropdown handlers');

// Render settings send typed edits and reflect native snapshots.
const beforeRender = events.length;
let renderState = {values: {bounds: true, chunkBounds: false, chunkBoundsWidth: 1, axis: 0, mode: 0, layer: 0, fill: 15, outline: 100,
  correctionSeeThrough: false, missingSeeThrough: false}, maximum: [0, 0, 0], context: 10, ack: 0, accepted: false};
const receiveRender = () => receive(JSON.stringify(renderState), 'lholo:render');
const renderRequests = () => events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.render.intent');
const ackRender = () => {
  const edit = JSON.parse(renderRequests().at(-1)[3].request);
  assert.equal(edit.context, renderState.context);
  assert.equal(edit.axis, renderState.values.axis);
  const values = {...renderState.values};
  for (const c of edit.changes) { assert.equal(c.expected, values[c.field]); values[c.field] = c.value; }
  values.layer = Math.min(values.layer, renderState.maximum[values.axis]);
  renderState = {...renderState, values, ack: edit.id, accepted: true};
  receiveRender();
};
receiveRender();
click(labels['page.render']);
assert.equal(selectNodes().length, 3);
assert.deepEqual(tree.root.findAllByProps({className: 'lholo-group-title'}).map(nodeText),
  ['section.projectionStyle', 'section.layerSettings', 'section.guideLines', 'section.seeThrough', 'section.correctionStyle']
    .map(key => labels[key]));
assert.equal(tree.root.findAllByProps({className: 'lholo-stepper'}).length, 1);
const pageChecks = () => tree.root.findAllByType('button').filter(node => node.props.className?.includes('lholo-checkbox'));
assert.equal(pageChecks().length, 4);
assert(pageChecks()[0].props.className.includes('is-checked'), 'Structure bounds enabled by default');
assert(!pageChecks()[1].props.className.includes('is-checked'), 'Chunk boundaries disabled by default');
assert(!pageChecks()[2].props.className.includes('is-checked'), 'Correction see-through disabled by default');
assert(!pageChecks()[3].props.className.includes('is-checked'), 'Missing see-through disabled by default');
const renderInputs = () => tree.root.findAllByType('input');
assert.equal(renderInputs().length, 3);
assert.equal(renderInputs()[0].props.value, '0', 'Zero-based layer default on Y axis');
assert.equal(renderInputs()[1].props.value, '15', 'Default fill opacity is 15%');
assert.equal(renderInputs()[2].props.value, '100', 'Default outline opacity is 100%');
assert(JSON.stringify(tree.toJSON()).includes('0 - 0（结构 Y 轴起点为 0）'));
const vibrantHint = tree.root.findByProps({className: 'lholo-muted lholo-vibrant-hint'});
assert.equal(nodeText(vibrantHint), labels['hint.vibrantVisuals']);
assert.equal(vibrantHint.parent.children.at(-1), vibrantHint, 'Vibrant Visuals hint follows the correction style controls');
assert.equal(nodeText(selectTrigger(2)), '1 × 1');
renderer.act(() => selectTrigger(2).props.onClick());
assert.deepEqual(tree.root.findByProps({className: 'lholo-select-options'}).findAllByType('button').map(nodeText),
  ['1 × 1', '3 × 3', '5 × 5']);
click('5 × 5');
renderer.act(() => selectTrigger(0).props.onClick());
assert.deepEqual(tree.root.findByProps({className: 'lholo-select-options'}).findAllByType('button').map(nodeText),
  [labels['combo.layerAxisY'], labels['combo.layerAxisX'], labels['combo.layerAxisMaterial']]);
click(labels['combo.layerAxisX']);
assert(JSON.stringify(tree.toJSON()).includes('0 - 0（结构 X 轴起点为 0）'));
renderer.act(() => selectTrigger(1).props.onClick());
assert.deepEqual(tree.root.findByProps({className: 'lholo-select-options'}).findAllByType('button').map(nodeText),
  [labels['combo.rangeAll'], labels['combo.rangeSingle'], labels['combo.rangeUpToCurrent'], labels['combo.rangeFromCurrent']]);
click(labels['combo.rangeSingle']);
renderer.act(() => selectTrigger(0).props.onClick());
click(labels['combo.layerAxisMaterial']);
assert.equal(renderInputs()[0].props.value, '1', 'Material axis displays 1-based material number');
assert(JSON.stringify(tree.toJSON()).includes('1 - 1（按材料清单顺序）'));
renderer.act(() => selectTrigger(1).props.onClick());
assert.deepEqual(tree.root.findByProps({className: 'lholo-select-options'}).findAllByType('button').map(nodeText),
  [labels['combo.materialAll'], labels['combo.materialSingle'], labels['combo.materialUpToCurrent'], labels['combo.materialFromCurrent']]);
click(labels['combo.materialUpToCurrent']);
const editRenderInput = (index, value) => renderer.act(() => {
  const input = inputMocks.get(renderInputs()[index].props['data-narrate']);
  input.value = value; input.listeners.get('input')();
});
const blurRenderInput = index => renderer.act(() => renderInputs()[index].props.onBlur());
editRenderInput(1, '150'); blurRenderInput(1);
assert.equal(renderInputs()[1].props.value, '100', 'Fill opacity clamps to 100');
editRenderInput(2, '-5'); blurRenderInput(2);
assert.equal(renderInputs()[2].props.value, '0', 'Outline opacity clamps to 0');
editRenderInput(1, '42'); blurRenderInput(1);
editRenderInput(1, '-'); blurRenderInput(1);
assert.equal(renderInputs()[1].props.value, '42', 'Incomplete opacity text restores last valid value on blur');
renderer.act(() => pageChecks()[0].props.onClick());
renderer.act(() => pageChecks()[1].props.onClick());
renderer.act(() => pageChecks()[2].props.onClick());
renderer.act(() => pageChecks()[3].props.onClick());
click(labels['tasks.nav']); click(labels['page.render']);
assert(!pageChecks()[0].props.className.includes('is-checked'), 'Render draft survives page navigation');
assert(pageChecks()[1].props.className.includes('is-checked'));
assert(pageChecks()[2].props.className.includes('is-checked'));
assert(pageChecks()[3].props.className.includes('is-checked'));
assert.equal(renderInputs()[1].props.value, '42');
assert.equal(renderInputs()[2].props.value, '0');
click(labels['button.resetCorrectionStyle']);
assert.equal(renderInputs()[1].props.value, '15', 'Reset restores 15% fill opacity');
assert.equal(renderInputs()[2].props.value, '100', 'Reset restores 100% outline opacity');
assert(events.length > beforeRender, 'Render settings use typed native intents');
assert.equal(renderRequests().length, 1, 'Only one render request in flight');
ackRender(); ackRender();
assert.equal(renderState.values.axis, 2);
assert.equal(renderState.values.bounds, false);
assert.equal(renderState.values.chunkBounds, true);
assert.equal(renderState.values.chunkBoundsWidth, 5);
assert.equal(renderState.values.correctionSeeThrough, true);
assert.equal(renderState.values.missingSeeThrough, true);
const beforeNativeRender = renderRequests().length;
renderState = {...renderState, maximum: [19, 7, 3], values: {...renderState.values, axis: 0, layer: 12, fill: 37}};
receiveRender();
assert.equal(renderInputs()[0].props.value, '12', 'Native display layer is reflected');
assert.equal(renderInputs()[1].props.value, '37');
assert(JSON.stringify(tree.toJSON()).includes('0 - 19'));
assert.equal(renderRequests().length, beforeNativeRender, 'Native updates do not echo requests');
renderer.act(() => selectTrigger(0).props.onClick()); click(labels['combo.layerAxisX']);
assert.equal(renderInputs()[0].props.value, '7', 'Axis switch clamps to native X limit');
ackRender();
editRenderInput(0, '5'); blurRenderInput(0);
editRenderInput(0, '6'); blurRenderInput(0);
ackRender();
assert.equal(renderInputs()[0].props.value, '6', 'Old ack retains latest layer input');
ackRender();
renderer.act(() => selectTrigger(0).props.onClick()); click(labels['combo.layerAxisMaterial']); ackRender();
assert.equal(renderInputs()[0].props.value, '4', 'Material numbering is one based with real count');
editRenderInput(0, '2'); blurRenderInput(0); ackRender();
assert.equal(renderState.values.layer, 1, 'Native material index stays zero based');
editRenderInput(1, '72'); blurRenderInput(1); ackRender();
editRenderInput(2, '25'); blurRenderInput(2); ackRender();
click(labels['button.resetCorrectionStyle']);
const resetRequest = JSON.parse(renderRequests().at(-1)[3].request);
assert.deepEqual(resetRequest.changes.map(c => c.field), ['fill', 'outline'], 'Style reset is one checked batch');
ackRender();
editRenderInput(1, '42'); blurRenderInput(1);
editRenderInput(1, '15'); blurRenderInput(1); receiveRender();
ackRender();
assert.equal(renderInputs()[1].props.value, '15', 'Render revert survives an unacknowledged snapshot');
ackRender();
const beforeNoopRender = renderRequests().length;
editRenderInput(1, '15'); blurRenderInput(1);
renderState = {...renderState, values: {...renderState.values, fill: 16}}; receiveRender();
assert.equal(renderInputs()[1].props.value, '16', 'Unchanged opacity cannot overwrite a later native update');
assert.equal(renderRequests().length, beforeNoopRender);
editRenderInput(1, '42'); blurRenderInput(1);
const conflicted = JSON.parse(renderRequests().at(-1)[3].request);
renderState = {...renderState, values: {...renderState.values, fill: 64}, ack: conflicted.id, accepted: false}; receiveRender();
assert.equal(renderInputs()[1].props.value, '64', 'Conflict restores native opacity');
editRenderInput(0, '3'); blurRenderInput(0);
renderState = {...renderState, context: 11, values: {...renderState.values, axis: 0, layer: 0}, maximum: [0, 0, 0]}; receiveRender();
assert.equal(renderInputs()[0].props.value, '0', 'New projection discards old layer edit');

// Connected settings use native state.
const fixture = JSON.parse(fs.readFileSync('preview/settings-fixture.json', 'utf8'));
const defaultHotkeys = () => fixture.defaults.map((b, slot) => ({...b, slot, capturing:false, display: ''}));
let settingsState = {localRangeAvailable: false, values: {...fixture.values}, hotkeys: defaultHotkeys(), languages: [
  {code:'en_US',name:'English'},{code:'ru_RU',name:'Русский'},{code:'zh_CN',name:'简体中文'},{code:'zh_TW',name:'繁體中文'}],
  consent:false, context:20, ack:0, accepted:false, hotkeysRevision:0};
const settingsRequests = () => events.filter(e => e[0] === 'facet:request' && e[1] === 'lholo.settings.intent');
const emitSettings = () => {
  const names = {37:'Left',38:'Up',39:'Right',40:'Down',4:labels['key.mouseMiddle'],5:labels['key.mouseSide1'],6:labels['key.mouseSide2']};
  settingsState.hotkeys = settingsState.hotkeys.map(b => ({...b,display:!b.key ? labels['key.notSet'] :
    ((b.modifiers&1)?'Ctrl + ':'')+((b.modifiers&2)?'Alt + ':'')+((b.modifiers&4)?'Shift + ':'')+(names[b.key]||String.fromCharCode(b.key))}));
  receive(JSON.stringify(settingsState), 'lholo:settings');
};
const ackSettings = () => {
  const i = JSON.parse(settingsRequests().at(-1)[3].request);
  assert(i.id > settingsState.ack); assert.equal(i.context,settingsState.context);
  settingsState = {...settingsState,ack:i.id,accepted:true};
  if (i.action === 'set') {
    assert.equal(i.expected,settingsState.values[i.field]);
    settingsState.values = {...settingsState.values,[i.field]:i.value};
  } else if (i.action === 'consent') {
    settingsState.consent=true;
    if (i.value !== 0) settingsState.values.activeMode=i.value;
  } else if (i.action !== 'resetPauseMenuButtonPosition') {
    assert.equal(i.hotkeysRevision,settingsState.hotkeysRevision);
    ++settingsState.hotkeysRevision;
    if (i.action==='capture') settingsState.hotkeys=settingsState.hotkeys.map(b=>({...b,capturing:b.slot===i.slot}));
    if (i.action==='clearHotkey') Object.assign(settingsState.hotkeys[i.slot],{key:0,modifiers:0,capturing:false});
    if (i.action==='resetHotkey') Object.assign(settingsState.hotkeys[i.slot],fixture.defaults[i.slot],{capturing:false});
    if (i.action==='resetHotkeys') {settingsState.hotkeys=defaultHotkeys();settingsState.values.altWheelOffsetEnabled=true;}
  }
  emitSettings();
};
const settleSettings = () => {for(let n=0;n<30 && settingsRequests().length && JSON.parse(settingsRequests().at(-1)[3].request).id>settingsState.ack;++n) ackSettings();};
const nativeCapture = (key,modifiers=0) => {
  const slot=settingsState.hotkeys.findIndex(b=>b.capturing);
  assert(slot>=0);
  if(key===122)return;
  settingsState.hotkeys=settingsState.hotkeys.map((b,n)=>({...b,capturing:false,
    ...(key===27?{}:n===slot?{key:[8,46].includes(key)?0:key,modifiers:[8,46].includes(key)?0:modifiers}
      :b.key===key&&b.modifiers===modifiers?{key:0,modifiers:0}:{})}));
  ++settingsState.hotkeysRevision;emitSettings();
};
emitSettings();
receive(JSON.stringify('hud'), 'lholo:menu-entry');
assert.equal(pageChecks().length, 9, 'native editor return selects the projection HUD tab');
projectionState({worldAvailable: false});
assert.equal(buttonByLabel(labels['hud.layout.edit']).props.disabled, true, 'HUD layout editing requires a world');
projectionState({worldAvailable: true});
click(labels['hud.layout.edit']);
assert(events.some(e=>e[0]==='query:subscribe/lholo.hud.edit-layout'), 'HUD editor entry uses the native command bridge');
assert.equal(pageChecks().length,9);
renderer.act(()=>pageChecks()[0].props.onClick());settleSettings();
assert.equal(settingsState.values.hudEnabled,false);
assert.equal(tree.root.findAllByProps({className: 'lholo-select-trigger'}).length, 0, 'HUD positions use drag editing instead of corner dropdowns');
for(let n=1;n<=8;++n)assert.equal(pageChecks()[n].props.disabled,true);
click(labels['hud.tabMaterials']);
assert.equal(pageChecks().length,2,'Materials HUD settings include stack conversion');
assert.equal(pageChecks()[1].props.disabled,true,'Conversion disabled while materials HUD is off');
const materialItemsInput = () => tree.root.findByProps({'data-narrate': labels['label.materialHudMaxItems']});
assert.equal(materialItemsInput().props.disabled,true);
assert.equal(pageChecks()[0].props.disabled,false,'Materials HUD remains independent of projection HUD');
renderer.act(()=>pageChecks()[0].props.onClick());settleSettings();
assert.equal(settingsState.values.materialHudEnabled,true);
assert.equal(settingsState.values.materialHudStackConversion,false);
assert.equal(pageChecks()[1].props.disabled,false);
assert.equal(materialItemsInput().props.disabled,false);
const editMaterialItems = text => renderer.act(()=>{const input=inputMocks.get(labels['label.materialHudMaxItems']);input.value=text;input.listeners.get('input')();});
editMaterialItems('5');settleSettings();
assert.equal(settingsState.values.materialHudMaxItems,5);
editMaterialItems('');settleSettings();
assert.equal(settingsState.values.materialHudMaxItems,5,'Empty draft does not overwrite native count');
renderer.act(()=>materialItemsInput().props.onBlur());
assert.equal(materialItemsInput().props.value,'5');
editMaterialItems('99');settleSettings();
assert.equal(settingsState.values.materialHudMaxItems,50);
renderer.act(()=>materialItemsInput().props.onBlur());
assert.equal(materialItemsInput().props.value,'50');
click('+');settleSettings();
assert.equal(settingsState.values.materialHudMaxItems,50,'Stepper respects upper bound');
click('-');settleSettings();
assert.equal(settingsState.values.materialHudMaxItems,49);
editMaterialItems('0');settleSettings();
assert.equal(settingsState.values.materialHudMaxItems,1);
renderer.act(()=>materialItemsInput().props.onBlur());
renderer.act(()=>pageChecks()[1].props.onClick());settleSettings();
assert.equal(settingsState.values.materialHudStackConversion,true);
renderer.act(()=>pageChecks()[1].props.onClick());settleSettings();
assert.equal(settingsState.values.materialHudStackConversion,false);
click(labels['hud.tabWrite']);
assert.equal(pageChecks().length,1,'Write HUD has its own independent settings tab');
assert.equal(settingsState.values.writeHudEnabled,true);
renderer.act(()=>pageChecks()[0].props.onClick());settleSettings();
assert.equal(settingsState.values.writeHudEnabled,false);
assert.equal(settingsState.values.materialHudEnabled,true,'Write HUD toggle does not affect other HUD panels');
click(labels['hud.tabCapture']);
assert.equal(pageChecks().length,1,'Capture HUD has its own independent settings tab');
assert.equal(settingsState.values.captureHudEnabled,true);
renderer.act(()=>pageChecks()[0].props.onClick());settleSettings();
assert.equal(settingsState.values.captureHudEnabled,false);
assert.equal(settingsState.values.writeHudEnabled,false,'Capture HUD toggle stays independent from Write HUD');
click(labels['hud.tabProjection']);
assert.equal(pageChecks().length,9);

// Consecutive local HUD changes cannot be lost to the first ack.
renderer.act(()=>pageChecks()[0].props.onClick());renderer.act(()=>pageChecks()[0].props.onClick());
emitSettings();
ackSettings(); assert(!pageChecks()[0].props.className.includes('is-checked'));settleSettings();
settingsState.values={...settingsState.values,hudEnabled:true,hudPosition:2};emitSettings();
assert.equal(tree.root.findAllByProps({className: 'lholo-select-trigger'}).length, 0);
click(labels['page.hotkeys']);
const hotkeyRows=()=>tree.root.findAllByProps({className:'lholo-hotkey-row'});
const hkButton=(n,b=0)=>hotkeyRows()[n].findAllByType('button')[b];
assert.equal(hotkeyRows().length,11);
const hotkeyGroups = () => tree.root.findAllByProps({className:'lholo-hotkey-group'});
assert.deepEqual(hotkeyGroups().map(group=>group.findByProps({className:'lholo-hotkey-group-title'}).children.join('')),
  ['hotkeys.group.menu','hotkeys.group.movement','hotkeys.group.layers','hotkeys.group.materials'].map(key=>labels[key]));
assert.deepEqual(hotkeyGroups().map(group=>group.findAllByProps({className:'lholo-hotkey-row'}).length),[1,6,2,2]);
assert.equal(hotkeyGroups()[1].findAllByProps({className:'lholo-hotkey-gesture'}).length,1,'Alt wheel remains with movement');
assert.equal(nodeText(hotkeyRows()[1].findByProps({className:'lholo-hotkey-label'})),labels['hotkey.moveLeft']);
assert.equal(nodeText(hotkeyRows()[9].findByProps({className:'lholo-hotkey-label'})),labels['hotkey.materialHudPreviousPage']);
assert.equal(nodeText(hkButton(9)),labels['key.notSet']);
assert.equal(nodeText(hkButton(10)),labels['key.notSet']);
renderer.act(()=>hkButton(9).props.onClick());ackSettings();
assert.equal(settingsState.hotkeys[9].capturing,true,'New paging slot uses existing native capture command');
settingsState.hotkeys[9]={...settingsState.hotkeys[9],key:74,modifiers:2,capturing:false,display:'Alt + J'};
++settingsState.hotkeysRevision;emitSettings();
assert.equal(nodeText(hkButton(9)),'Alt + J');
renderer.act(()=>hkButton(9,1).props.onClick());ackSettings();
assert.equal(settingsState.hotkeys[9].key,0,'Reset paging shortcut returns to unbound');
assert.equal(nodeText(hkButton(0)),'Alt + M');
renderer.act(()=>hkButton(7,2).props.onClick());ackSettings();
renderer.act(()=>hkButton(7).props.onClick());ackSettings();
assert.equal(nodeText(hkButton(7)),labels['hint.pressKeys']);
assert.equal(dropdownListeners.size,0,'Game frontend installs no DOM hotkey capture listeners');
nativeCapture(122);assert.equal(nodeText(hkButton(7)),labels['hint.pressKeys']);
nativeCapture(27);assert.equal(nodeText(hkButton(7)),labels['key.notSet']);
renderer.act(()=>hkButton(7).props.onClick());ackSettings();nativeCapture(77,2);
assert.equal(nodeText(hkButton(7)),'Alt + M');assert.equal(nodeText(hkButton(0)),labels['key.notSet']);
renderer.act(()=>hkButton(7).props.onClick());ackSettings();nativeCapture(8);
assert.equal(nodeText(hkButton(7)),labels['key.notSet']);
renderer.act(()=>hkButton(8).props.onClick());ackSettings();nativeCapture(5,1);
assert.equal(nodeText(hkButton(8)),'Ctrl + '+labels['key.mouseSide1']);
renderer.act(()=>hkButton(8,2).props.onClick());ackSettings();
assert.equal(nodeText(hkButton(8)),labels['key.notSet']);
renderer.act(()=>hkButton(0,1).props.onClick());ackSettings();assert.equal(nodeText(hkButton(0)),'Alt + M');
renderer.act(()=>pageChecks()[0].props.onClick());settleSettings();
assert.equal(settingsState.values.altWheelOffsetEnabled,false);
click(labels['button.resetAllHotkeys']);ackSettings();assert(settingsState.values.altWheelOffsetEnabled);
renderer.act(()=>hkButton(1).props.onClick());ackSettings();click(labels['page.interface']);
assert(events.some(e=>e[0]==='query:subscribe/lholo.hotkeys.cancel'),'Leaving hotkey page cancels native capture');
settingsState.hotkeys=settingsState.hotkeys.map(b=>({...b,capturing:false}));++settingsState.hotkeysRevision;emitSettings();
assert.equal(tree.root.findAllByType('input').length,1,'OreUI interface page exposes native-backed UI scale stepper');
assert(JSON.stringify(tree.toJSON()).includes(labels['label.uiScale']));
const uiScaleInput = () => tree.root.findByProps({'data-narrate': labels['label.uiScale']});
assert.equal(uiScaleInput().props.value,'1.0');
click('+');settleSettings();
assert.equal(settingsState.values.uiScalePercent,110);
assert.equal(uiScaleInput().props.value,'1.1');
click('-');settleSettings();
assert.equal(settingsState.values.uiScalePercent,100);
const editUiScale = text => {
  renderer.act(()=>{const input=inputMocks.get(labels['label.uiScale']);input.value=text;input.listeners.get('input')();});
  renderer.act(()=>uiScaleInput().props.onBlur());
  settleSettings();
};
editUiScale('1.5');
assert.equal(settingsState.values.uiScalePercent,150);
assert.equal(uiScaleInput().props.value,'1.5');
editUiScale('0.1');
assert.equal(settingsState.values.uiScalePercent,50,'UI scale clamps to 0.5 minimum');
editUiScale('3.0');
assert.equal(settingsState.values.uiScalePercent,200,'UI scale clamps to 2.0 maximum');
editUiScale('1.0');
assert.equal(settingsState.values.uiScalePercent,100);
assert.equal(settingsState.values.pauseMenuButtonEnabled, true);
click(labels['label.pauseMenuButtonEnabled']); settleSettings();
assert.equal(settingsState.values.pauseMenuButtonEnabled, false);
assert.equal(settingsState.values.pauseMenuButtonLocked, true);
const lockPosition = pageChecks().find(button => nodeText(button) === labels['label.pauseMenuButtonLocked']);
assert(lockPosition.props.className.includes('lholo-checkbox-row'));
const positionRow = tree.root.findAllByProps({className:'lholo-group-row'})
  .find(row => nodeText(row).includes(labels['label.pauseMenuButtonPosition']));
const resetPosition = positionRow.findByProps({className:'lholo-group-row-control'}).findByType('button');
assert.equal(nodeText(resetPosition), labels['button.resetPauseMenuButtonPosition']);
renderer.act(() => lockPosition.props.onClick()); settleSettings();
assert.equal(settingsState.values.pauseMenuButtonLocked, false);
const revisionBeforePositionReset = settingsState.hotkeysRevision;
click(labels['button.resetPauseMenuButtonPosition']); settleSettings();
assert.equal(JSON.parse(settingsRequests().at(-1)[3].request).action, 'resetPauseMenuButtonPosition');
assert.equal(settingsState.values.pauseMenuButtonLocked, false);
assert.equal(settingsState.hotkeysRevision, revisionBeforePositionReset);
assert.equal(settingsState.values.pauseMenuButtonEnabled, false);
click(labels['label.pauseMenuButtonEnabled']); settleSettings();
assert.equal(settingsState.values.pauseMenuButtonEnabled, true);
// Choices come from the native registry, including future locales.
settingsState.languages.push({code:'test_NEW',name:'Native extra language'});emitSettings();
renderer.act(()=>selectTrigger(0).props.onClick());click('Native extra language');settleSettings();
assert.equal(settingsState.values.language,'test_NEW');
settingsState.values={...settingsState.values,language:'en_US'};emitSettings();
assert.equal(nodeText(selectTrigger(0)),'English');
// A changed translation event rerenders the open menu without remounting.
const translated={...labels,'section.interfaceSettings':'Settings live'};receive(JSON.stringify(translated));
assert(JSON.stringify(tree.toJSON()).includes('Settings live'));receive(JSON.stringify(labels));
click(labels['page.experimental']);
assert.equal(pageChecks().length,7);
const placementColumns = tree.root.findAllByProps({className:'lholo-settings-column'});
assert.equal(placementColumns.length,2);
assert(nodeText(placementColumns[0]).includes(labels['placement.groupModes']));
assert(nodeText(placementColumns[0]).includes(labels['checkbox.rangePlace']));
assert(!nodeText(placementColumns[0]).includes(labels['checkbox.localPlacementLiquidsDisabled']));
assert(nodeText(placementColumns[1]).includes(labels['placement.groupRestock']));
assert(nodeText(placementColumns[1]).includes(labels['checkbox.localCreativeRestockOverwrite']));
assert(nodeText(pageChecks()[4]).includes(labels['checkbox.localCreativeRestock']));
assert(!pageChecks()[4].props.className.includes('is-checked'));
assert(nodeText(pageChecks()[5]).includes(labels['checkbox.localCreativeRestockOverwrite']));
assert(!pageChecks()[5].props.className.includes('is-checked'));
assert(!pageChecks()[5].props.disabled, 'Overwrite can be configured before enabling creative restock');
renderer.act(()=>pageChecks()[5].props.onClick());settleSettings();
assert.equal(settingsState.values.localCreativeRestockOverwrite,true);
assert.equal(settingsState.values.localCreativeRestock,false);
assert(pageChecks()[5].props.className.includes('is-checked'));
renderer.act(()=>pageChecks()[4].props.onClick());settleSettings();
assert.equal(settingsState.values.localCreativeRestock,true);
renderer.act(()=>pageChecks()[4].props.onClick());settleSettings();
assert.equal(settingsState.values.localCreativeRestock,false);
renderer.act(()=>pageChecks()[5].props.onClick());settleSettings();
assert.equal(settingsState.values.localCreativeRestockOverwrite,false);
assert(nodeText(pageChecks()[3]).includes(labels['checkbox.localShulkerRestock']));
assert(!pageChecks()[3].props.className.includes('is-checked'));
renderer.act(()=>pageChecks()[3].props.onClick());settleSettings();
assert.equal(settingsState.values.localShulkerRestock,true);
assert(pageChecks()[3].props.className.includes('is-checked'));
renderer.act(()=>pageChecks()[3].props.onClick());settleSettings();
assert.equal(settingsState.values.localShulkerRestock,false);
assert(pageChecks()[2].props.disabled, 'Singleplayer placement requires the native availability flag');
assert(nodeText(pageChecks()[6]).includes(labels['checkbox.localPlacementLiquidsDisabled']));
assert(pageChecks()[6].props.className.includes('is-checked'), 'Automatic liquid placement is disabled by default');
renderer.act(()=>pageChecks()[6].props.onClick());
settleSettings();
assert.equal(settingsState.values.localPlacementLiquidsDisabled,false);
assert.equal(settingsState.values.activeMode,0);
settingsState.localRangeAvailable = true;
emitSettings();
assert(!pageChecks()[2].props.disabled);
renderer.act(()=>pageChecks()[2].props.onClick());
assert(!pageChecks()[2].props.className.includes('is-checked'), 'Singleplayer placement waits for native acknowledgement');
settleSettings();
assert.equal(settingsState.values.activeMode,4);
assert(!settingsState.consent);
assert(pageChecks()[2].props.className.includes('is-checked'));
assert(nodeText(pageChecks()[1]).includes(labels['checkbox.easyPlace']));
renderer.act(()=>pageChecks()[1].props.onClick());settleSettings();
assert.equal(settingsState.values.activeMode,5);
assert(pageChecks()[1].props.className.includes('is-checked'));
assert(!pageChecks()[2].props.className.includes('is-checked'));
assert(nodeText(pageChecks()[0]).includes(labels['checkbox.manualPlace']));
renderer.act(()=>pageChecks()[0].props.onClick());settleSettings();
assert.equal(settingsState.values.activeMode,6);
assert(pageChecks()[0].props.className.includes('is-checked'));
assert(!pageChecks()[1].props.className.includes('is-checked'));
assert(!pageChecks()[2].props.className.includes('is-checked'));
click(labels['placement.tabLegacy']);
assert.equal(pageChecks().length,3);
renderer.act(()=>pageChecks()[0].props.onClick());
const consentBackdrop=tree.root.findByProps({className:'lholo-modal-backdrop'});
let consentContainer=consentBackdrop.parent;
while(consentContainer && !consentContainer.props.className) consentContainer=consentContainer.parent;
assert.equal(consentContainer.props.className,'lholo-backdrop',
  'Consent modal must sit outside the clipped page viewport');
const beforeCancel=settingsRequests().length;click(labels['button.cancel']);
assert.equal(settingsRequests().length,beforeCancel,'Cancelling consent never sends an enable intent');
renderer.act(()=>pageChecks()[1].props.onClick());click(labels['button.consentEnable']);
assert.equal(settingsState.consent,false,'Frontend does not grant native consent optimistically');
ackSettings();assert(settingsState.consent);assert.equal(settingsState.values.activeMode,2);
assert(pageChecks()[1].props.className.includes('is-checked'));
renderer.act(()=>pageChecks()[2].props.onClick());settleSettings();
assert.equal(settingsState.values.activeMode,3);assert(!pageChecks()[1].props.className.includes('is-checked'));
const beforePlacementTabs=settingsRequests().length;
click(labels['placement.tabSingleplayer']);
assert(!pageChecks()[0].props.className.includes('is-checked'));
assert(!pageChecks()[1].props.className.includes('is-checked'));
assert(!pageChecks()[2].props.className.includes('is-checked'));
click(labels['placement.tabLegacy']);
assert(pageChecks()[2].props.className.includes('is-checked'));
assert.equal(settingsRequests().length,beforePlacementTabs,'Switching placement tabs leaves the active mode alone');
const expInputs=()=>tree.root.findAllByType('input');
const editExp=(n,text)=>renderer.act(()=>{const input=inputMocks.get(expInputs()[n].props['data-narrate']);input.value=text;input.listeners.get('input')();});
const blurExp=n=>renderer.act(()=>expInputs()[n].props.onBlur());
click(labels['placement.tabSingleplayer']);
editExp(0,'100');blurExp(0);settleSettings();
assert.equal(settingsState.values.localPlacementRadius,64);
assert.equal(settingsState.values.placementRadius,4);
click(labels['placement.tabLegacy']);
editExp(0,'8');blurExp(0);settleSettings();assert.equal(settingsState.values.placementRadius,4);
editExp(0,'2');blurExp(0);settleSettings();assert.equal(settingsState.values.placementRadius,2);
editExp(1,'99');blurExp(1);settleSettings();assert.equal(settingsState.values.autoPlacementCooldown,60);
editExp(1,'-');blurExp(1);assert.equal(expInputs()[1].props.value,'60');
editExp(1,'20');blurExp(1);const conflict=JSON.parse(settingsRequests().at(-1)[3].request);
settingsState={...settingsState,ack:conflict.id,accepted:false,values:{...settingsState.values,autoPlacementCooldown:17}};emitSettings();
assert.equal(expInputs()[1].props.value,'17','Rejected edit restores authoritative value');
renderer.act(()=>pageChecks()[0].props.onClick());
settingsState={...settingsState,context:21,values:{...settingsState.values,activeMode:0}};emitSettings();
assert(pageChecks().every(b=>!b.props.className.includes('is-checked')),'World context reset clears pending mode');
click(labels['tasks.nav']);

click(labels['menu.close']);
assert(events.some(args => args[0] === 'query:subscribe/lholo.menu.close'));
renderer.act(() => tree.unmount());
assert.equal(listeners.size, 0);
assert([...inputMocks.values()].every(input => input.listeners.size === 0), 'DOM input subscriptions clean up');
mount();
assert.equal(listeners.size, 12);
receive(JSON.stringify(labels));
emitTasks();projectionState({hasProjection:true});
assert.equal(tree.root.findByProps({'data-narrate':labels['tasks.path']}).props.value, selectedTaskPath,
  'Reopened menu restores the native task file snapshot');
renderer.act(() => tree.unmount());
assert.equal(listeners.size, 0);
assert([...inputMocks.values()].every(input => input.listeners.size === 0), 'DOM input subscriptions clean up');

// The version adapter preserves native focus/input and sound ownership.
const theme = { press: 'press', hover: 'hover', focus: 'focus' };
const adapterContext = {
  window: { engine: { trigger() {} } },
  i: value => value, C: value => value,
  F: (map, deps, inputs) => map(...inputs),
  R() {}, Ge() {}, W() {}, M() {}, G() {}, l: Symbol('NO_VALUE'),
  e: { createElement: (type, props, ...children) => ({ type, props, children }) },
  Zs: Symbol('native-input'), zf: Symbol('native-scroll'), Ec: v => v * 10, Lo: () => theme,
  uw: Symbol('native-shell'), Cl: Symbol('native-route'), cl: Symbol('native-transition'),
  qN: Symbol('native-error'), IP: Symbol('native-semantics'), yG: Symbol('native-wrapper'),
  DN: Symbol('native-completion'), hN: Symbol('native-input-legends'),
};
vm.createContext(adapterContext);
vm.runInContext(fs.readFileSync('../tools/oreui/runtime_adapter.js', 'utf8'), adapterContext);
const button = adapterContext.window.__LHoloOreUiRuntime.Interactive({ label: 'LHolo', className: 'lholo-button', children: 'LHolo', onClick() {} });
assert.equal(button.type, adapterContext.Zs);
assert.equal(button.props.soundEffectPressed, theme.press);
assert.equal(button.props.soundEffectHovered, theme.hover);
assert.equal(button.props.soundEffectFocused, theme.focus);
const disabled = adapterContext.window.__LHoloOreUiRuntime.Interactive({ label: 'Browse', className: 'lholo-button', disabled: true });
assert.equal(disabled.props.disabled, true);
assert.equal(adapterContext.window.__LHoloOreUiRuntime.TextField, undefined, 'No vanilla visual input component');
assert.equal(adapterContext.window.__LHoloOreUiRuntime.Switch, undefined, 'No vanilla visual switch component');
assert.equal(button.children[0], 'LHolo', 'LHolo authors the primitive children');
const scroll = adapterContext.window.__LHoloOreUiRuntime.Scroll({children: 'content'});
assert.equal(scroll.type, adapterContext.zf);
assert.equal(scroll.props.floating, true);
assert.equal(scroll.props.scrollbarClassName, 'lholo-hidden-scrollbar');
assert.equal(scroll.props.disableScrolling, undefined);
const shell = adapterContext.window.__LHoloOreUiRuntime.Shell({component: 'lholo-page'});
assert.equal(shell.type, adapterContext.uw);
assert.equal(shell.props.defaultRoute, '/lholo-menu');
assert.equal(typeof shell.props.wrapperComponent, 'function');
assert.equal(typeof adapterContext.window.__LHoloOreUiRuntime.setUiScale, 'function');
assert.equal(shell.children[0].type, adapterContext.Cl);
assert.equal(shell.children[0].props.component, 'lholo-page');
const completion = adapterContext.window.__LHoloOreUiRuntime.Completion();
assert.equal(completion.children[0].type, adapterContext.DN);
assert.equal(completion.children[1].type, adapterContext.DN);
assert.equal(completion.children[2].type, adapterContext.hN);
const icon = adapterContext.window.__LHoloOreUiRuntime.ItemIcon({ itemId: 'minecraft:stone' });
assert.equal(icon.type, 'fast-img');
assert.equal(icon.props.src, 'geo-item://stone?width=16&height=16');
assert.equal(icon.props.style.width, '16px');
assert.equal(icon.props.style.height, '16px');
assert(adapterContext.window.__LHoloOreUiRuntime.ItemIcon({itemId: 'custom:stone'}).props.src.startsWith('geo-item://custom:stone?'),
  'Version adapter preserves non-vanilla namespaces');
const bannerIcon = data => new URL(adapterContext.window.__LHoloOreUiRuntime.ItemIcon({itemId: 'minecraft:banner', iconData: data}).props.src);
const plain = bannerIcon({id: 10, bag: '{"#banner_type":0}'}), ominous = bannerIcon({id: 11, bag: '{"#banner_type":1}'});
assert.notEqual(plain.searchParams.get('id'), ominous.searchParams.get('id'), 'Banner variants have separate atlas tiles');
assert.equal(plain.searchParams.get('bag'), '{"#banner_type":0}', 'Ordinary banner data survives URL encoding');
assert.equal(ominous.searchParams.get('bag'), '{"#banner_type":1}', 'Ominous banner data survives URL encoding');
console.log('Menu tests passed: task navigation and native catalog, deletion confirmations, task material entry, capture/export, transform/render/HUD/hotkeys/language/experimental settings, subscription cleanup and runtime adapters.');
