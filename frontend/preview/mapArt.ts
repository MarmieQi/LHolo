import type { CropArea, MapArtAction, MapArtState } from '../src/platform/mapArtBridge';

function sampleSource() {
  const canvas = document.createElement('canvas');
  canvas.width = 128;
  canvas.height = 256;
  const ctx = canvas.getContext('2d')!;
  const polygon = (color: string, points: number[][]) => {
    ctx.fillStyle = color;
    ctx.beginPath();
    for (const [x, y] of points) ctx.lineTo(x, y);
    ctx.fill();
  };
  ctx.fillStyle = '#54738e';
  ctx.fillRect(0, 0, 128, 256);
  ctx.fillStyle = '#29484d';
  ctx.fillRect(0, 192, 128, 64);
  ctx.translate(0, 64);
  ctx.fillStyle = '#dfae74';
  ctx.fillRect(80, 21, 20, 20);
  polygon('#6c7680', [[0,78], [28,50], [37,58], [64,36], [102,74], [127,57], [128,92], [0,92]]);
  polygon('#d1c6ae', [[44,55], [64,36], [85,57], [69,51], [63,55], [56,51]]);
  polygon('#43565c', [[0,81], [25,66], [62,84], [90,72], [128,86], [128,106], [0,106]]);
  polygon('#29484d', [[0,100], [35,95], [56,101], [83,93], [128,97], [128,128], [0,128]]);
  polygon('#729494', [[80,100], [99,103], [93,108], [65,114], [100,120], [108,128], [76,128], [52,118], [56,112], [85,105]]);
  return canvas;
}

function scaleRgb(rgb: number, factor: number) {
  const channel = (shift: number) => Math.min(255, Math.floor(((rgb >> shift) & 0xff) * factor));
  return (channel(16) << 16) | (channel(8) << 8) | channel(0);
}

function previewShades(rgb: number): readonly [number, number, number] {
  return [scaleRgb(rgb, 180 / 220), rgb, scaleRgb(rgb, 255 / 220)];
}

export function createPreviewMapArt(publish: (state: MapArtState) => void, notice: (text: string) => void) {
  let state: MapArtState = {busy: false, mapsX: 1, mapsZ: 1, mapGridLimit: 8, dither: 3, resample: 1, mode: 0, maxHeight: 128, heightRange: [3, 320], palette: [
    {rgb: 0x1a1a1a, shades: previewShades(0x1a1a1a), block: 'minecraft:black_concrete', name: '黑色混凝土', blocks: [
      {id: 'minecraft:black_concrete', name: '黑色混凝土'},
      {id: 'minecraft:black_wool', name: '黑色羊毛'},
      {id: 'minecraft:obsidian', name: '黑曜石'},
    ]},
    {rgb: 0x43565c, shades: previewShades(0x43565c), block: 'minecraft:gray_terracotta', name: '灰色陶瓦', blocks: [
      {id: 'minecraft:gray_terracotta', name: '灰色陶瓦'},
    ]},
    {rgb: 0x54738e, shades: previewShades(0x54738e), block: 'minecraft:light_blue_terracotta', name: '淡蓝色陶瓦', blocks: [
      {id: 'minecraft:light_blue_terracotta', name: '淡蓝色陶瓦'},
    ]},
    {rgb: 0x729494, shades: previewShades(0x729494), block: 'minecraft:cyan_terracotta', name: '青色陶瓦', blocks: [
      {id: 'minecraft:cyan_terracotta', name: '青色陶瓦'},
    ]},
    {rgb: 0x9b3631, shades: previewShades(0x9b3631), block: 'minecraft:red_concrete', name: '红色混凝土', blocks: [
      {id: 'minecraft:red_concrete', name: '红色混凝土'},
      {id: 'minecraft:red_wool', name: '红色羊毛'},
    ]},
    {rgb: 0xd1c6ae, shades: previewShades(0xd1c6ae), block: 'minecraft:white_terracotta', name: '白色陶瓦', blocks: [
      {id: 'minecraft:white_terracotta', name: '白色陶瓦'},
    ]},
    {rgb: 0xdfae74, shades: previewShades(0xdfae74), block: 'minecraft:yellow_terracotta', name: '黄色陶瓦', blocks: [
      {id: 'minecraft:yellow_terracotta', name: '黄色陶瓦'},
    ]},
  ], status: '', imageName: '', previewUrl: '', source: null};
  const image = sampleSource();
  let selectedCrop: CropArea | undefined;
  let cropMode: MapArtState['mode'] | undefined;
  const cropSource = (mapsX: number, mapsZ: number, initialCrop?: CropArea) => ({
    url: image.toDataURL('image/png'), width: image.width, height: image.height,
    mapsX, mapsZ, initialCrop,
  });
  const modeSettings = [
    {mapsX: state.mapsX, mapsZ: state.mapsZ, dither: state.dither},
    {mapsX: 1, mapsZ: 1, dither: 3},
  ];

  const stairMaxHeight = (mapsX: number, mapsZ: number) => {
    const maxCells = Math.floor((640 * 1024 * 1024 - 1024) / 4);
    const footprint = (mapsX * 128) * (mapsZ * 128 + 1);
    return Math.max(3, Math.min(320, Math.floor(maxCells / footprint)));
  };

  const setGrid = (mode: MapArtState['mode'], mapsX: number, mapsZ: number) => {
    const limit = mode === 1 ? stairMaxHeight(mapsX, mapsZ) : state.heightRange[1];
    const dither = mode === state.mode ? state.dither : modeSettings[mode].dither;
    state = {...state, mode, mapsX, mapsZ, dither, heightRange: [3, limit],
      maxHeight: mode === 1 ? Math.min(state.maxHeight, limit) : state.maxHeight};
  };

  return {
    request(action: MapArtAction) {
      if (action === 'mode:0' || action === 'mode:1') {
        const mode = action === 'mode:1' ? 1 : 0;
        if (mode !== state.mode) {
          modeSettings[state.mode] = {mapsX: state.mapsX, mapsZ: state.mapsZ, dither: state.dither};
          const {mapsX, mapsZ} = modeSettings[mode];
          if (state.imageName && mapsX * state.mapsZ !== mapsZ * state.mapsX) {
            cropMode = mode;
            state = {...state, source: cropSource(mapsX, mapsZ, selectedCrop)};
          } else {
            setGrid(mode, mapsX, mapsZ);
          }
        }
      }
      if (action.startsWith('height:') && state.mode === 1) {
        const height = Number(action.slice(7));
        if (height >= state.heightRange[0] && height <= state.heightRange[1])
          state = {...state, maxHeight: height};
      }
      if (action === 'open') state = {...state, source: cropSource(state.mapsX, state.mapsZ)};
      if (action === 'recrop' && state.imageName)
        state = {...state, source: cropSource(state.mapsX, state.mapsZ, selectedCrop)};
      if (action.startsWith('size:')) {
        const [, xText, zText] = action.split(':');
        const nextX = Number(xText), nextZ = Number(zText);
        if (state.imageName) {
          state = {...state, source: cropSource(nextX, nextZ, selectedCrop)};
        } else if (nextX >= 1 && nextX <= state.mapGridLimit && nextZ >= 1 && nextZ <= state.mapGridLimit) {
          setGrid(state.mode, nextX, nextZ);
        }
      }
      if (action.startsWith('dither:')) {
        const next = Number(action.slice(7));
        if (next >= 0 && next <= 3) state = {...state, dither: next};
      }
      if (action.startsWith('resample:')) {
        const next = Number(action.slice(9));
        if (next >= 0 && next <= 2) state = {...state, resample: next};
      }
      if (action.startsWith('crop:') && state.source) {
        const [x, y, width, height, mapsX, mapsZ] = action.slice(5).split(':').map(Number);
        selectedCrop = {x, y, width, height};
        const previewUrl = state.source.url;
        setGrid(cropMode ?? state.mode, mapsX, mapsZ);
        cropMode = undefined;
        state = {...state, imageName: 'mountains.png', previewUrl, source: null};
      }
      if (action === 'cancelCrop') {
        cropMode = undefined;
        state = {...state, source: null};
      }
      if (action.startsWith('block:')) {
        const rest = action.slice(6);
        const sep = rest.indexOf(':');
        const rgb = Number(rest.slice(0, sep));
        const blockId = rest.slice(sep + 1);
        state = {...state, palette: state.palette.map(item => {
          if (item.rgb !== rgb) return item;
          const next = item.blocks.find(b => b.id === blockId);
          return next ? {...item, block: next.id, name: next.name} : item;
        })};
      }
      if (action.startsWith('toggle:')) {
        const rgb = Number(action.slice(7));
        const enabled = state.palette.filter(item => !item.disabled).length;
        state = {...state, palette: state.palette.map(item => {
          if (item.rgb !== rgb) return item;
          if (!item.disabled && enabled <= 1) return item;
          return {...item, disabled: !item.disabled};
        })};
      }
      if (action === 'enableAll')
        state = {...state, palette: state.palette.map(item => ({...item, disabled: false}))};
      if (action === 'resetPalette')
        state = {...state, palette: state.palette.map(item => ({
          ...item, disabled: false, block: item.blocks[0].id, name: item.blocks[0].name,
        }))};
      if (action === 'export') notice('开发预览：已模拟导出，未生成结构文件。');
      queueMicrotask(() => publish(state));
    },
  };
}
