import { useCallback, useEffect, useState } from 'react';
import { mapArtBridge, type MapArtState } from '../platform/mapArtBridge';

export type PaletteConfirmAction = 'enableAll' | 'resetPalette';

export function useMapArt(enabled: boolean) {
  const [state, setState] = useState<MapArtState>();
  const [paletteOpen, setPaletteOpen] = useState(false);
  const [mapPreviewOpen, setMapPreviewOpen] = useState(false);
  const [pickingRgb, setPickingRgb] = useState<number | null>(null);
  const [confirmAction, setConfirmAction] = useState<PaletteConfirmAction | null>(null);
  useEffect(() => {
    if (!enabled) {
      setPaletteOpen(false);
      setMapPreviewOpen(false);
      setPickingRgb(null);
      setConfirmAction(null);
      return;
    }
    const unsubscribe = mapArtBridge.subscribe(setState);
    mapArtBridge.submit('refresh');
    return unsubscribe;
  }, [enabled]);
  const pickingColor = enabled && paletteOpen && pickingRgb !== null
    ? state?.palette.find(item => item.rgb === pickingRgb) ?? null
    : null;
  const enabledCount = state?.palette.filter(item => !item.disabled).length ?? 0;
  const openPaletteModal = useCallback(() => setPaletteOpen(true), []);
  const closePaletteModal = useCallback(() => {
    setPaletteOpen(false);
    setPickingRgb(null);
    setConfirmAction(null);
  }, []);
  const openMapPreview = useCallback(() => setMapPreviewOpen(true), []);
  const closeMapPreview = useCallback(() => setMapPreviewOpen(false), []);
  const openBlockPicker = useCallback((rgb: number) => setPickingRgb(rgb), []);
  const closeBlockPicker = useCallback(() => setPickingRgb(null), []);
  const selectBlock = useCallback((rgb: number, blockId: string) => {
    mapArtBridge.submit(`block:${rgb}:${blockId}`);
    setPickingRgb(null);
  }, []);
  const toggleColor = useCallback((rgb: number) => {
    mapArtBridge.submit(`toggle:${rgb}`);
  }, []);
  const openConfirm = useCallback((action: PaletteConfirmAction) => setConfirmAction(action), []);
  const closeConfirm = useCallback(() => setConfirmAction(null), []);
  const runConfirmedAction = useCallback(() => {
    if (!confirmAction) return;
    mapArtBridge.submit(confirmAction);
    setConfirmAction(null);
  }, [confirmAction]);
  return {
    state,
    submit: mapArtBridge.submit,
    enabledCount,
    paletteOpen,
    openPaletteModal,
    closePaletteModal,
    mapPreviewOpen,
    openMapPreview,
    closeMapPreview,
    pickingColor,
    openBlockPicker,
    closeBlockPicker,
    selectBlock,
    toggleColor,
    confirmAction,
    openConfirm,
    closeConfirm,
    runConfirmedAction,
  };
}

export type MapArtControls = ReturnType<typeof useMapArt>;
