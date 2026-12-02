import { useEffect, useState } from 'react';
import { mapArtBridge, type MapArtState } from '../platform/mapArtBridge';

export function useMapArt(enabled: boolean) {
  const [state, setState] = useState<MapArtState>();
  useEffect(() => {
    if (!enabled) return;
    const unsubscribe = mapArtBridge.subscribe(setState);
    mapArtBridge.submit('refresh');
    return unsubscribe;
  }, [enabled]);
  return {state, submit: mapArtBridge.submit};
}

export type MapArtControls = ReturnType<typeof useMapArt>;
