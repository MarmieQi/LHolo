import './bridge';

export type MapArtAction =
  | 'refresh'
  | 'open'
  | 'export'
  | 'cancelCrop'
  | 'enableAll'
  | 'resetPalette'
  | `size:${number}:${number}`
  | `dither:${number}`
  | `crop:${number}:${number}:${number}:${number}:${number}:${number}`
  | `block:${number}:${string}`
  | `toggle:${number}`;

export interface MapArtBlockOption {
  id: string;
  name: string;
}

export interface MapArtColor {
  rgb: number;
  block: string;
  name: string;
  blocks: readonly MapArtBlockOption[];
  disabled?: boolean;
}

export interface MapArtSource {
  url: string;
  width: number;
  height: number;
  imageName: string;
}

export interface MapArtState {
  busy: boolean;
  mapsX: number;
  mapsZ: number;
  dither: number;
  palette: readonly MapArtColor[];
  status: string;
  imageName: string;
  previewUrl: string;
  source: MapArtSource | null;
}

const facet = 'lholo.map-art.intent';

export const mapArtBridge = {
  subscribe(listener: (state: MapArtState) => void) {
    const receive = (payload: string) => listener(JSON.parse(payload) as MapArtState);
    window.engine.on('lholo:map-art', receive);
    return () => window.engine.off('lholo:map-art', receive);
  },
  submit(request: MapArtAction) {
    window.engine.trigger('facet:discard', facet);
    window.engine.trigger('facet:request', facet, facet, {request});
  },
};
