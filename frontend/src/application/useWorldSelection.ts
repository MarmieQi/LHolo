import { useCallback, useEffect, useRef, useState } from 'react';
import { worldSelectionBridge, type CaptureMode, type WorldSelectionAction, type CaptureDraft, type CapturePoint, type WorldSelectionState } from '../platform/worldSelectionBridge';

const pointText = (point: CapturePoint | null) => point ? `${point.x} ${point.y} ${point.z}` : '';

function parsePoint(text: string): CapturePoint | null | undefined {
  const trimmed = text.trim();
  if (!trimmed) return null;
  const parts = trimmed.split(/\s+/);
  if (parts.length !== 3) return undefined;
  const coordinates: number[] = [];
  for (const part of parts) {
    const match = /^(-?\d+)(?:\.\d*)?$|^-?\.\d+$/.exec(part);
    if (!match) return undefined;
    const value = Number(match[1] ?? 0);
    if (value < -2147483648 || value > 2147483647) return undefined;
    coordinates.push(value);
  }
  const [x, y, z] = coordinates;
  return { x, y, z };
}

function sameDraft(left: CaptureDraft, right: CaptureDraft) {
  const pointEqual = (a: CapturePoint | null, b: CapturePoint | null) => a === b
    || (!!a && !!b && a.x === b.x && a.y === b.y && a.z === b.z);
  return left.mode === right.mode && pointEqual(left.first, right.first) && pointEqual(left.second, right.second)
    && left.includeEntities === right.includeEntities;
}

export function useWorldSelection() {
  const [state, setState] = useState<WorldSelectionState | null>(null);
  const [mode, updateMode] = useState<CaptureMode>('singleplayer');
  const [first, updateFirst] = useState('');
  const [second, updateSecond] = useState('');
  const [includeEntities, updateIncludeEntities] = useState(false);
  const [pendingAction, setPendingAction] = useState<WorldSelectionAction | null>(null);
  const lastRevision = useRef<number | null>(null);
  const nextId = useRef(0);
  const pending = useRef<{id: number; action: WorldSelectionAction; draft: CaptureDraft} | null>(null);
  const editVersion = useRef(0);
  const failedVersion = useRef<number | null>(null);
  const setMode = useCallback((value: CaptureMode) => { ++editVersion.current; updateMode(value); }, []);
  const setFirst = useCallback((text: string) => { ++editVersion.current; updateFirst(text); }, []);
  const setSecond = useCallback((text: string) => { ++editVersion.current; updateSecond(text); }, []);
  const setIncludeEntities = useCallback((value: boolean) => { ++editVersion.current; updateIncludeEntities(value); }, []);
  useEffect(() => worldSelectionBridge.subscribe(next => {
    const request = pending.current;
    const acknowledged = request !== null && next.ack >= request.id;
    const ownEdit = acknowledged && request.action === 'apply' && !next.error
      && next.worldAvailable && sameDraft(next.draft, request.draft);
    setState(next);
    nextId.current = Math.max(nextId.current, next.ack);
    if (lastRevision.current !== next.revision) {
      lastRevision.current = next.revision;
      // An acknowledgement of an older automatic edit must not overwrite text
      // entered while that request was in flight. External resets still sync.
      if (!ownEdit) {
        updateMode(next.draft.mode);
        updateFirst(pointText(next.draft.first));
        updateSecond(pointText(next.draft.second));
        updateIncludeEntities(next.draft.includeEntities);
      }
    }
    if (acknowledged) {
      if (request.action === 'apply' && next.error) failedVersion.current = editVersion.current;
      pending.current = null;
      setPendingAction(null);
    }
  }), []);
  const firstPoint = parsePoint(first), secondPoint = parsePoint(second);
  const finishPoint = (slot: 'first' | 'second') => {
    const point = slot === 'first' ? firstPoint : secondPoint;
    if (point === undefined) return;
    const update = slot === 'first' ? updateFirst : updateSecond;
    update(pointText(point));
  };
  const valid = firstPoint !== undefined && secondPoint !== undefined;
  const draft: CaptureDraft | null = valid
    ? { mode, first: firstPoint!, second: secondPoint!, includeEntities } : null;
  // Like the old menu, incomplete text keeps that point's last native value;
  // valid edits to the other point and the entity flag can still synchronize.
  const syncDraft: CaptureDraft = {
    mode,
    first: firstPoint || state?.draft.first || null,
    second: secondPoint || state?.draft.second || null,
    includeEntities,
  };
  const send = useCallback((action: WorldSelectionAction, value: CaptureDraft) => {
    if (!state || !state.worldAvailable || state.busy || pending.current) return;
    const id = ++nextId.current;
    pending.current = { id, action, draft: value };
    setPendingAction(action);
    try {
      worldSelectionBridge.submit(action, value, state.revision, id);
    }
    catch {
      failedVersion.current = editVersion.current;
      pending.current = null; setPendingAction(null);
    }
  }, [state]);
  useEffect(() => {
    if (state?.worldAvailable && !state.busy && !pending.current
      && failedVersion.current !== editVersion.current && !sameDraft(syncDraft, state.draft)) send('apply', syncDraft);
  }, [syncDraft, state, send]);
  const submit = useCallback((action: WorldSelectionAction) => {
    const captureAction = action === 'start' || action === 'save';
    if (captureAction && (!draft?.first || !draft.second)) return;
    if (state) send(action, action === 'clear' ? state.draft : (captureAction ? draft! : syncDraft));
  }, [draft, syncDraft, state, send]);
  const busy = !!state?.busy || pendingAction !== null;
  // Keep typing enabled during automatic synchronization; only explicit game
  // actions and save dialogs lock the editor. New edits coalesce after ack.
  const editingBusy = busy && pendingAction !== 'apply';
  return { state, mode, setMode, first, second, setFirst, setSecond, includeEntities, setIncludeEntities,
    valid, draft, busy, editingBusy, submit, finishPoint, cancel: worldSelectionBridge.cancel };
}
export type WorldSelectionControls = ReturnType<typeof useWorldSelection>;
