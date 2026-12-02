import React from 'react';
import type { PaletteConfirmAction } from '../../application/useMapArt';
import { LHoloButton, LHoloCloseButton } from '../../components/LHoloControls';
import { LHoloItemIcon } from '../../components/LHoloItemIcon';
import type { MenuLabels } from '../../platform/bridge';
import type { MapArtColor } from '../../platform/mapArtBridge';
import { NativeInteractive, NativeScrollView } from '../../platform/native';

function toHex(rgb: number) {
  return '#' + rgb.toString(16).padStart(6, '0').toUpperCase();
}

export function MapArtColorSwatch({rgb, shades, stairMode}: {
  rgb: number;
  shades?: readonly [number, number, number];
  stairMode: boolean;
}) {
  if (stairMode && shades) {
    return <div className="lholo-map-art-swatch is-stair">
      {shades.map((shade, index) => (
        <div key={index} className="lholo-map-art-swatch-shade" style={{backgroundColor: toHex(shade)}} />
      ))}
    </div>;
  }
  return <span className="lholo-map-art-swatch" style={{backgroundColor: toHex(rgb)}} />;
}

export function MapArtPaletteModal({labels, palette, disabled, stairMode, onPickBlock, onRequestConfirm, onClose}: {
  labels: MenuLabels;
  palette: readonly MapArtColor[];
  disabled: boolean;
  stairMode: boolean;
  onPickBlock(rgb: number): void;
  onRequestConfirm(action: PaletteConfirmAction): void;
  onClose(): void;
}) {
  const totalCount = palette.length;
  const disabledCount = palette.filter(item => item.disabled).length;
  const enabledCount = totalCount - disabledCount;
  const hasCustomizations = disabledCount > 0
    || palette.some(item => item.blocks.length > 0 && item.block !== item.blocks[0].id);
  const summaryValues = [String(totalCount), String(enabledCount), String(disabledCount)];
  let valueIndex = 0;
  const summary = labels['mapArt.paletteSummary'].replace(/%s/g, () => summaryValues[valueIndex++] ?? '');

  return <div className="lholo-modal-backdrop">
    <div className="lholo-material-modal lholo-map-art-palette-modal" role="dialog" aria-modal="true"
      aria-label={labels['mapArt.palette']}>
      <div className="lholo-material-modal-header">
        <div className="lholo-material-title">{labels['mapArt.palette']}</div>
        <LHoloCloseButton label={labels['button.close']} onClick={onClose} />
      </div>
      <div className="lholo-material-filter-card lholo-map-art-palette-toolbar">
        <div className="lholo-material-summary lholo-map-art-palette-summary">{summary}</div>
        <div className="lholo-map-art-palette-actions">
          <LHoloButton
            label={labels['mapArt.enableAll']}
            disabled={disabled || disabledCount === 0}
            onClick={() => onRequestConfirm({ kind: 'enableAll' })}
          />
          <LHoloButton
            label={labels['mapArt.resetPalette']}
            disabled={disabled || !hasCustomizations}
            onClick={() => onRequestConfirm({ kind: 'resetPalette' })}
          />
        </div>
      </div>
      <div className="lholo-map-art-palette-viewport">
        <NativeScrollView>
          <div className="lholo-map-art-palette">
            {palette.map(({rgb, shades, block, name, blocks, disabled: colorDisabled}) => {
              const hex = toHex(rgb);
              return <div className="lholo-map-art-cell" key={rgb}>
                <NativeInteractive label={`${hex} ${name}`} disabled={disabled}
                  className="lholo-map-art-color is-selectable" onClick={() => onPickBlock(rgb)}>
                  {blocks.length > 1 && <span className="lholo-map-art-badge">{blocks.length}</span>}
                  <MapArtColorSwatch rgb={rgb} shades={shades} stairMode={stairMode} />
                  <div className="lholo-map-art-color-label">
                    <div className="lholo-map-art-hex">{hex}</div>
                    <div className="lholo-map-art-block">
                      <LHoloItemIcon iconId={block} />
                      <div className="lholo-map-art-block-name">{name}</div>
                    </div>
                  </div>
                  {colorDisabled && <div className="lholo-map-art-disabled-cross" />}
                </NativeInteractive>
              </div>;
            })}
          </div>
        </NativeScrollView>
      </div>
    </div>
  </div>;
}

export function MapArtPaletteConfirmModal({labels, action, disabled, onConfirm, onCancel}: {
  labels: MenuLabels;
  action: PaletteConfirmAction;
  disabled: boolean;
  onConfirm(): void;
  onCancel(): void;
}) {
  const title = action.kind === 'disableColor'
    ? labels['mapArt.disableColor']
    : labels[action.kind === 'enableAll' ? 'mapArt.enableAll' : 'mapArt.resetPalette'];
  const prompt = action.kind === 'disableColor'
    ? labels['mapArt.disableColorPrompt'].replace('%s', action.name)
    : labels[action.kind === 'enableAll' ? 'mapArt.enableAllPrompt' : 'mapArt.resetPalettePrompt'];
  return <div className="lholo-modal-backdrop" onClick={onCancel}>
    <div className="lholo-modal" role="dialog" aria-modal="true" aria-label={title}
      style={{ width: '30rem', maxWidth: '90vw' }} onClick={e => e.stopPropagation?.()}>
      <div className="lholo-modal-title">{title}</div>
      <div className="lholo-transform-divider" />
      <div className="lholo-modal-input-group">
        <div className="lholo-modal-paragraph">{prompt}</div>
      </div>
      <div className="lholo-transform-divider" />
      <div className="lholo-action-row" style={{ marginTop: '0.9rem', justifyContent: 'flex-end' }}>
        <LHoloButton label={labels['tasks.confirm']} disabled={disabled} onClick={onConfirm} />
        <LHoloButton label={labels['button.cancel']} onClick={onCancel} />
      </div>
    </div>
  </div>;
}
