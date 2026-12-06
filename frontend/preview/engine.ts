import type {WorldSelectionState} from '../src/platform/worldSelectionBridge';
import type {CaptureState, ProjectionState, MaterialsState, MaterialItem, MenuLabels, TransformState, TransformEdit, RenderState, RenderEdit} from '../src/platform/bridge';
import type {TaskState} from '../src/platform/taskBridge';
import {createPreviewSettings} from './settings';
import {createPreviewTasks} from './tasks';
import {createPreviewMapArt} from './mapArt';
import type {MapArtAction} from '../src/platform/mapArtBridge';
import type {SettingsIntent} from '../src/platform/settingsBridge';

// Development-only native-boundary simulation. Never included by src/index.tsx.
export function createPreviewEngine(labels: MenuLabels, notice: (message: string) => void) {
  const listeners = new Map<string, Set<(payload: string) => void>>();
  let generation = 0;
  let transform: TransformState = {values:{rotation:0,mirror:0,x:0,y:0,z:0},context:0,ack:0,accepted:false};
  let render: RenderState = {values:{bounds:true,chunkBounds:false,chunkBoundsWidth:1,axis:0,mode:0,layer:0,fill:15,outline:100,correctionSeeThrough:false,missingSeeThrough:false},maximum:[0,0,0],context:0,ack:0,accepted:false};
  const previewMaterials: readonly MaterialItem[] = [
    { displayName: '砂岩', typeName: 'minecraft:sandstone', iconId: 'sandstone', count: 141542, missing: 48200, available: 128 },
    { displayName: '白色混凝土', typeName: 'minecraft:white_concrete', iconId: 'white_concrete', count: 131839, missing: 131839, available: 64 },
    { displayName: '橡树叶', typeName: 'minecraft:oak_leaves', iconId: 'oak_leaves', count: 50624, missing: 0, available: 32 },
    { displayName: '青色玻璃', typeName: 'minecraft:cyan_stained_glass', iconId: 'cyan_stained_glass', count: 19196, missing: 120, available: 256 },
    { displayName: '草方块', typeName: 'minecraft:grass_block', iconId: 'grass_block', count: 13938, missing: 340, available: 0 },
    { displayName: '石砖', typeName: 'minecraft:stone_bricks', iconId: 'stone_bricks', count: 12809, missing: 0, available: 0 },
    { displayName: '青色玻璃板', typeName: 'minecraft:cyan_stained_glass_pane', iconId: 'cyan_stained_glass_pane', count: 10738, missing: 85, available: 64 },
    { displayName: '', nameKey: 'material.water', typeName: 'minecraft:water', iconId: 'minecraft:water', count: 16, missing: 4, available: null },
  ];

  const previewRenderMaterials: readonly MaterialItem[] = [
    { displayName: '砂岩', typeName: 'minecraft:sandstone', iconId: 'sandstone', count: 1280, missing: 420, available: 128 },
    { displayName: '白色混凝土', typeName: 'minecraft:white_concrete', iconId: 'white_concrete', count: 960, missing: 960, available: 64 },
    { displayName: '青色玻璃', typeName: 'minecraft:cyan_stained_glass', iconId: 'cyan_stained_glass', count: 192, missing: 120, available: 256 },
    { displayName: '石砖', typeName: 'minecraft:stone_bricks', iconId: 'stone_bricks', count: 80, missing: 0, available: 0 },
  ];

  let materials: MaterialsState = {ready:false,progressReady:false,progressScanning:false,scope:'all',items:[]};
  let projection: ProjectionState = {worldAvailable:true,loading:false,hasProjection:false};
  let customCapture: CaptureState = {
    ack:0,worldAvailable:true,busy:false,customStatus:'',maxCustomCells:2147483647,maxRequestBytes:262144,error:'',
  };
  let worldSelection: WorldSelectionState = {
    draft:{mode:'singleplayer',first:null,second:null,includeEntities:false},revision:0,ack:0,
    worldAvailable:true,singleplayerAvailable:true,busy:false,status:labels['captureStatus.needTwoPoints'],error:'',
    capture:{active:false,ready:false,selectionLoaded:false,done:0,total:0,phase:''},
  };
  const emit = (name: string, value: unknown) => {
    const payload = JSON.stringify(value);
    listeners.get(name)?.forEach(listener => listener(payload));
  };
  const publish = () => {
    tasks.publish();
    emit('lholo:preview',previewStatus);
    emit('lholo:write', {ack:0,worldRevision:0,busy:false,localAvailable:false,commandAvailable:false,mode:"local",targetName:"",skipAir:false,skipPlaced:false,progress:{active:false,canResume:false,done:0,total:0,failedSkipped:0,state:""},dimension:null,result:''});
    emit('lholo:materials',materials);
    emit('lholo:capture',customCapture);
    emit('lholo:world-selection',worldSelection);
    emit('lholo:transform',transform);
    emit('lholo:render',render);
    settings.publish();
  };
  let previewStatus = {ack:0,accepted:false,error:''};
  const settings = createPreviewSettings(emit,publish);
  const mapArt = createPreviewMapArt(state => emit('lholo:map-art', state), notice);
  const tasks = createPreviewTasks((name,value) => {
    const state=value as TaskState;
    projection={worldAvailable:state.worldAvailable,loading:state.loading,hasProjection:!!state.activeTaskId};
    emit('lholo:projection',projection);
    emit(name,value);
  });
  const later = (callback: () => void) => {
    const current=generation;
    setTimeout(() => {if(generation===current){callback();publish();}},350);
  };
  const engine: typeof window.engine = {
    on(name,callback) {
      if(!listeners.has(name))listeners.set(name,new Set());
      listeners.get(name)!.add(callback);
    },
    off(name,callback) {listeners.get(name)?.delete(callback);},
    trigger(name,...args) {
      if(name==='facet:discard')return;
      if (name === 'facet:request' && args[0] === 'lholo.map-art.intent') {
        mapArt.request((args[2] as {request: MapArtAction}).request); return;
      }
      if (name === 'facet:request' && args[0] === 'lholo.preview.intent') {
        const request = JSON.parse((args[2] as {request:string}).request);
        previewStatus = {ack:request.id,accepted:false,error:'结构预览使用游戏原生场景，请在游戏内验证。'};
        queueMicrotask(publish); return;
      }
      if (name === 'facet:request' && args[0] === 'lholo.tasks.intent') {
        tasks.request(JSON.parse((args[2] as {request: string}).request)); return;
      }
      if (name === 'facet:request' && args[0] === 'lholo.settings.intent') {
        settings.request(JSON.parse((args[2] as {request: string}).request) as SettingsIntent); return;
      }
      if (name === 'facet:request' && args[0] === 'lholo.render.intent') {
        const edit: RenderEdit = JSON.parse((args[2] as {request: string}).request);
        const layers = edit.changes.some(c => ['axis', 'mode', 'layer'].includes(c.field));
        const accepted = edit.context === render.context && (!layers || edit.axis === render.values.axis)
          && edit.changes.every(c => render.values[c.field] === c.expected);
        const values = {...render.values};
        if (accepted) {
          for (const c of edit.changes) Object.assign(values, {[c.field]: c.value});
          if (layers) values.layer = Math.min(values.layer, render.maximum[values.axis]);
        }
        render = {...render, values, ack: edit.id, accepted};
        queueMicrotask(publish); return;
      }
      if (name === 'facet:request' && args[0] === 'lholo.transform.intent') {
        const edit: TransformEdit = JSON.parse((args[2] as { request: string }).request);
        const accepted = edit.context === transform.context && transform.values[edit.field] === edit.expected;
        transform = { ...transform, ack: edit.id, accepted,
          values: accepted ? { ...transform.values, [edit.field]: edit.value } : transform.values };
        queueMicrotask(publish); return;
      }
      if (name === 'facet:request' && args[0] === 'lholo.capture.intent') {
        if (customCapture.busy) return;
        const {id} = JSON.parse((args[2] as {request: string}).request);
        customCapture = {...customCapture, ack:id, busy:true, customStatus:'', error:''}; publish();
        later(() => { customCapture = {...customCapture, busy:false, customStatus:'开发预览：已模拟导出，未生成结构文件'}; });
        return;
      }
      if (name === 'facet:request' && args[0] === 'lholo.world-selection.intent') {
        const request = JSON.parse((args[2] as { request: string }).request);
        if (request.action === 'cancel' && worldSelection.capture.active) {
          worldSelection = {...worldSelection, busy:false, capture:{...worldSelection.capture, active:false,
            phase:labels['captureStatus.cancelled']}};
          publish();
          return;
        }
        if (worldSelection.busy) return;
        if (!worldSelection.worldAvailable || request.revision !== worldSelection.revision) {
          worldSelection = { ...worldSelection, ack: request.id, error: labels['oreui.captureChanged'] }; publish(); return;
        }
        worldSelection = { ...worldSelection, draft: request.draft, ack: request.id, error: '' };
        if (request.action === 'clear') worldSelection.draft = { mode: 'singleplayer', first: null, second: null, includeEntities: false };
        else if (request.action === 'first') worldSelection.draft.first = { x: -79, y: -60, z: 43 };
        else if (request.action === 'second') worldSelection.draft.second = { x: -80, y: -60, z: 29 };
        worldSelection = { ...worldSelection, revision: worldSelection.revision + 1,
          status: labels[worldSelection.draft.first && worldSelection.draft.second
            ? 'captureStatus.selectionReady' : 'captureStatus.needTwoPoints'] };
        if (request.action === 'start') {
          worldSelection = {...worldSelection, busy:true, capture:{active:true,ready:false,selectionLoaded:false,done:1,total:2,
            phase:labels['captureStatus.waitingChunks']}};
          publish();
          later(() => {
            if (!worldSelection.capture.active || worldSelection.ack !== request.id) return;
            worldSelection = {...worldSelection, busy:false, capture:{active:false,ready:true,selectionLoaded:false,done:2,total:2,
              phase:labels['captureStatus.readyToSave']}};
          });
        } else if (request.action === 'save') {
          worldSelection = {...worldSelection, capture:{...worldSelection.capture,
            phase:'开发预览：已模拟导出，未生成结构文件'}};
          publish();
        } else publish();
        return;
      }

      switch(name.replace('query:subscribe/','')) {
        case 'lholo.hud.edit-layout': notice('HUD 布局编辑使用游戏原生界面，请在游戏内验证。');break;
        case 'lholo.hotkeys.cancel': settings.cancel();break;
        case 'lholo.menu.ready':
          emit('lholo:menu-entry','tasks');
          queueMicrotask(() => {emit('lholo:menu-labels',labels);publish();});break;
        case 'lholo.menu.close': notice('这是浏览器开发预览。关闭此标签页即可退出。');break;
        case 'lholo.materials.request':
          materials=projection.hasProjection?{ready:true,progressReady:true,progressScanning:false,scope:'all',items:previewMaterials}:{ready:false,progressReady:false,progressScanning:false,scope:'all',items:[]};publish();break;
        case 'lholo.materials.request-render':
          materials=projection.hasProjection?{ready:true,progressReady:true,progressScanning:false,scope:'render',items:previewRenderMaterials}:{ready:false,progressReady:false,progressScanning:false,scope:'render',items:[]};publish();break;
        case 'lholo.capture.blocks':
          emit('lholo:capture-blocks', [
            {id:'minecraft:stone_bricks', name:'石砖'},
            {id:'minecraft:mossy_stone_bricks', name:'苔石砖'},
            {id:'minecraft:cracked_stone_bricks', name:'裂纹石砖'},
            {id:'minecraft:oak_planks', name:'橡木木板'},
            {id:'minecraft:glass', name:'玻璃'},
            {id:'minecraft:diamond_ore', name:'钻石矿石'},
            {id:'minecraft:deepslate_diamond_ore', name:'深板岩钻石矿石'},
          ]);break;
      }
    },
  };
  return {engine,scenario(name: string) {
    ++generation;settings.contextChanged();
    render={...render,context:render.context+1};
    transform={...transform,context:transform.context+1,values:{rotation:0,mirror:0,x:0,y:0,z:0}};
    projection={...projection,loading:false,worldAvailable:name!=='no-world'};
    customCapture={...customCapture,busy:false,worldAvailable:projection.worldAvailable,error:''};
    worldSelection={...worldSelection,busy:false,worldAvailable:name!=='no-world',revision:worldSelection.revision+1,error:'',capture:{active:false,ready:false,selectionLoaded:false,done:0,total:0,phase:''}};
    if(name==='loaded') {
      projection={...projection,hasProjection:true};render={...render,maximum:[11,15,4]};
      materials={ready:true,progressReady:true,progressScanning:false,scope:'all',items:previewMaterials};
    } else if(name==='selection') {
      worldSelection={...worldSelection,status:labels['captureStatus.selectionReady'],draft:{mode:'singleplayer',first:{x:-79,y:-60,z:43},second:{x:-80,y:-60,z:29},includeEntities:false}};
    } else if(name==='no-world'||name==='reset') {
      projection={...projection,hasProjection:false};materials={ready:false,progressReady:false,progressScanning:false,scope:'all',items:[]};
      render={...render,maximum:[0,0,0],values:{...render.values,axis:0,mode:0,layer:0}};
      worldSelection={...worldSelection,status:labels[name==='no-world'?'captureStatus.noWorld':'captureStatus.needTwoPoints'],draft:{mode:'singleplayer',first:null,second:null,includeEntities:false}};
    }
    tasks.context(projection.worldAvailable,projection.hasProjection);
    publish();notice('开发预览：已切换模拟状态。');
  }};
}
