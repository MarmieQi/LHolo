import React from 'react';
import type { WorldSelectionControls } from '../../application/useWorldSelection';
import type { StructurePreviewControls } from '../../application/useStructurePreview';
import { selectionMetrics } from '../../application/selectionMetrics';
import type { MenuLabels } from '../../platform/bridge';
import {
  LHoloButton,
  LHoloCheckbox,
  LHoloSectionGroup,
  LHoloSettingRow,
  LHoloTextField,
} from '../../components/LHoloControls';
import { LHoloSelect } from '../../components/LHoloSelect';

export function WorldSelectionPanel({ labels, selection, preview }: {
  labels: MenuLabels;
  selection: WorldSelectionControls;
  preview: StructurePreviewControls;
}) {
  const { state, mode, setMode, first, second, setFirst, setSecond, includeEntities, setIncludeEntities, valid, draft, busy, editingBusy, submit, finishPoint, cancel } = selection;
  const disabled = !state?.worldAvailable || busy;
  const editorDisabled = !state?.worldAvailable || editingBusy;
  const metrics = selectionMetrics(draft);
  const capture = state?.capture;
  const save = capture?.ready || capture?.selectionLoaded;
  const singleplayerUnavailable = mode === 'singleplayer' && !state?.singleplayerAvailable;
  const statusText = capture?.phase || state?.status || labels['captureStatus.noWorld'];
  const showReturnHint = mode === 'singleplayer' && !!capture?.active;
  return <>
    <LHoloSectionGroup title={labels['section.captureSelection']}>
      <LHoloSettingRow label={labels['label.captureMode']}>
        <LHoloSelect label={labels['label.captureMode']} value={mode === 'singleplayer' ? 0 : 1}
          options={[labels['combo.captureModeSingleplayer'], labels['combo.captureModeClient']]}
          disabled={editorDisabled}
          onChange={index => setMode(index === 0 ? 'singleplayer' : 'client')} />
      </LHoloSettingRow>
    </LHoloSectionGroup>
    <div className="lholo-muted">{labels[mode === 'singleplayer' ? 'hint.captureSingleplayer' : 'hint.captureClientOnly']}</div>
    <div className="lholo-status">
      {showReturnHint ? `${statusText} · ${labels['hint.captureReturnToGame']}` : statusText}
    </div>
    {!!capture?.total && <div className="lholo-muted">
      {labels['capture.progress'].replace('%s', String(capture.done)).replace('%s', String(capture.total))}
    </div>}
    <LHoloSectionGroup>
      {([['first', first, setFirst, 'label.capturePoint1'], ['second', second, setSecond, 'label.capturePoint2']] as const)
        .map(([slot, point, setPoint, label]) => (
          <LHoloSettingRow
            key={slot}
            label={
              <div className="lholo-capture-point-left">
                <div className="lholo-capture-point-title">{labels[label]}</div>
                <LHoloTextField className="lholo-capture-coord-input" label={labels[label] + ' XYZ'} placeholder="X Y Z"
                  value={point} onChange={setPoint} onBlur={() => finishPoint(slot)} disabled={editorDisabled} />
              </div>
            }
          >
            <LHoloButton label={labels['button.usePlayerPosition']}
              disabled={disabled} onClick={() => submit(slot)} />
          </LHoloSettingRow>
        ))}
    </LHoloSectionGroup>
    {!valid && <div className="lholo-notice">{labels['oreui.invalidCoordinates']}</div>}
    {metrics && <CaptureMetrics labels={labels} {...metrics} />}
    {mode === 'singleplayer' && <LHoloSectionGroup className="lholo-capture-entities">
      <LHoloCheckbox row label={labels['checkbox.includeEntities']}
        value={includeEntities} onChange={setIncludeEntities} disabled={editorDisabled} />
    </LHoloSectionGroup>}
    <div className="lholo-action-row">
      <LHoloButton label={labels['button.clearSelection']} disabled={disabled} onClick={() => submit('clear')} />
      <LHoloButton label={labels['preview.open']}
        disabled={disabled || !preview.canRequest || !valid || !draft?.first || !draft.second}
        onClick={() => state && draft && preview.openCaptureWorld(draft, state.revision)} />
      {capture?.active
        ? <LHoloButton label={labels['capture.cancel']} onClick={cancel} />
        : <LHoloButton label={labels[save ? 'capture.save' : 'capture.start']}
          disabled={disabled || singleplayerUnavailable || !valid || !draft?.first || !draft.second}
          onClick={() => { preview.clearError(); submit(save ? 'save' : 'start'); }} />}
    </div>
    {singleplayerUnavailable && <div className="lholo-notice">{labels['captureStatus.singleplayerUnsupported']}</div>}
    {editingBusy && !capture?.active && <div className="lholo-notice">{labels['oreui.captureBusy']}</div>}
    {preview.error && <div className="lholo-notice">{preview.error}</div>}
    {state?.error && <div className="lholo-notice">{state.error}</div>}
  </>;
}

function CaptureMetrics({ labels, dimensions, volume }: {
  labels: MenuLabels; dimensions: number[]; volume: string;
}) {
  let axis = 0;
  return <>
    <div className="lholo-muted">{labels['label.captureSize'].replace(/%llu/g, () => String(dimensions[axis++]))}</div>
    <div className="lholo-muted">{labels['label.captureVolume'].replace('%llu', volume)}</div>
  </>;
}
