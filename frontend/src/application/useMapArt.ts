import { useCallback, useEffect, useState } from 'react';
import type { MapArtAlgorithmKind } from '../pages/create/MapArtAlgorithmInfoModal';
import { mapArtBridge, type MapArtState } from '../platform/mapArtBridge';

export type PaletteConfirmAction =
  | { kind: 'enableAll' }
  | { kind: 'resetPalette' }
  | { kind: 'disableColor'; rgb: number; name: string };

export function useMapArt(enabled: boolean) {
  const [state, setState] = useState<MapArtState>();
  const [paletteOpen, setPaletteOpen] = useState(false);
  const [mapPreviewOpen, setMapPreviewOpen] = useState(false);
  const [algorithmInfo, setAlgorithmInfo] = useState<MapArtAlgorithmKind | null>(null);
  const [pickingRgb, setPickingRgb] = useState<number | null>(null);
  const [confirmAction, setConfirmAction] = useState<PaletteConfirmAction | null>(null);
  useEffect(() => {
    if (!enabled) {
      setPaletteOpen(false);
      setMapPreviewOpen(false);
      setAlgorithmInfo(null);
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
  const openAlgorithmInfo = useCallback((kind: MapArtAlgorithmKind) => setAlgorithmInfo(kind), []);
  const closeAlgorithmInfo = useCallback(() => setAlgorithmInfo(null), []);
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
    if (confirmAction.kind === 'disableColor') mapArtBridge.submit(`toggle:${confirmAction.rgb}`);
    else mapArtBridge.submit(confirmAction.kind);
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
    algorithmInfo,
    openAlgorithmInfo,
    closeAlgorithmInfo,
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
