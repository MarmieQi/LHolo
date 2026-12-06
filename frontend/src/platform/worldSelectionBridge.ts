export type CaptureMode = 'client' | 'singleplayer';
export interface CapturePoint { x: number; y: number; z: number }
export interface CaptureDraft {
  mode: CaptureMode;
  first: CapturePoint | null;
  second: CapturePoint | null;
  includeEntities: boolean;
}
export type WorldSelectionAction = 'apply' | 'first' | 'second' | 'clear' | 'start' | 'save';
export interface WorldSelectionState {
  draft: CaptureDraft;
  revision: number;
  ack: number;
  worldAvailable: boolean;
  singleplayerAvailable: boolean;
  busy: boolean;
  status: string;
  error: string;
  capture: {active: boolean; ready: boolean; selectionLoaded: boolean; done: number; total: number; phase: string};
}

function parseWorldSelection(payload: string): WorldSelectionState {
  const state = JSON.parse(payload);
  const validPoint = (point: unknown) => point === null || (!!point && typeof point === 'object'
    && ['x', 'y', 'z'].every(axis => {
      const value = (point as Record<string, unknown>)[axis];
      return typeof value === 'number' && Number.isInteger(value) && value >= -2147483648 && value <= 2147483647;
    }));
  const validMode = (mode: unknown) => mode === 'client' || mode === 'singleplayer';
  if (!state || typeof state !== 'object' || !state.draft
    || !validMode(state.draft.mode)
    || !validPoint(state.draft.first) || !validPoint(state.draft.second)
    || typeof state.draft.includeEntities !== 'boolean'
    || !Number.isSafeInteger(state.revision) || state.revision < 0
    || !Number.isSafeInteger(state.ack) || state.ack < 0
    || typeof state.worldAvailable !== 'boolean' || typeof state.singleplayerAvailable !== 'boolean'
    || typeof state.busy !== 'boolean'
    || typeof state.capture?.active !== 'boolean' || typeof state.capture.ready !== 'boolean'
    || typeof state.capture.selectionLoaded !== 'boolean' || typeof state.capture.phase !== 'string'
    || !Number.isSafeInteger(state.capture.done) || !Number.isSafeInteger(state.capture.total)
    || typeof state.status !== 'string'
    || typeof state.error !== 'string') throw new Error('Invalid LHolo capture state');
  return state as WorldSelectionState;
}

const facet = 'lholo.world-selection.intent';
function send(request: object) {
  window.engine.trigger('facet:discard', facet);
  window.engine.trigger('facet:request', facet, facet, {request: JSON.stringify(request)});
}
const event = 'lholo:world-selection';

export const worldSelectionBridge = {
  subscribe(listener: (state: WorldSelectionState) => void) {
    const receive = (payload: string) => {
      try { listener(parseWorldSelection(payload)); }
      catch (error) { console.error(error); }
    };
    window.engine.on(event, receive);
    return () => window.engine.off(event, receive);
  },
  submit(action: WorldSelectionAction, draft: CaptureDraft, revision: number, id: number) {
    send({action, draft, revision, id, ...((action === 'start' || action === 'save') && {mode: draft.mode})});
  },
  cancel: () => send({action: 'cancel'}),
};
