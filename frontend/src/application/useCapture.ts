import { useEffect, useRef, useState } from 'react';
import type { CaptureBridge, CaptureState, CustomCaptureDraft } from '../platform/bridge';

export function useCapture(bridge: CaptureBridge) {
  const [state, setState] = useState<CaptureState | null>(null);
  const [pending, setPending] = useState(false);
  const [customRequestTooLarge, setCustomRequestTooLarge] = useState(false);
  const nextId = useRef(0);
  const pendingId = useRef(0);
  useEffect(() => bridge.subscribeCapture(next => {
    setState(next);
    nextId.current = Math.max(nextId.current, next.ack);
    if (pendingId.current && next.ack >= pendingId.current) {
      pendingId.current = 0;
      setPending(false);
    }
  }), [bridge]);

  const exportCustom = (custom: CustomCaptureDraft) => {
    if (!state || state.busy || pendingId.current) return;
    const id = ++nextId.current;
    pendingId.current = id;
    setPending(true);
    try {
      const sent = bridge.exportCustom(custom, id, state.maxRequestBytes);
      setCustomRequestTooLarge(!sent);
      if (sent) return;
    } catch {
      // The view can close while sending the request.
    }
    pendingId.current = 0;
    setPending(false);
  };
  const busy = !!state?.busy || pending;
  return { state, busy, exportCustom, customRequestTooLarge,
    subscribeCustomBlocks: bridge.subscribeCustomBlocks, requestCustomBlocks: bridge.requestCustomBlocks };
}
export type CaptureControls = ReturnType<typeof useCapture>;
