import React from 'react';
import { LHoloButton, LHoloCloseButton } from '../../components/LHoloControls';
import { LHoloItemIcon } from '../../components/LHoloItemIcon';
import type { MenuLabels } from '../../platform/bridge';
import type { MapArtColor } from '../../platform/mapArtBridge';
import { NativeInteractive, NativeScrollView } from '../../platform/native';
import { MapArtColorSwatch } from './MapArtPaletteModal';

export function MapArtBlockModal({labels, color, stairMode, disabled, canDisable, onSelect, onToggleDisabled, onClose}: {
  labels: MenuLabels;
  color: MapArtColor;
  stairMode: boolean;
  disabled: boolean;
  canDisable: boolean;
  onSelect(blockId: string): void;
  onToggleDisabled(): void;
  onClose(): void;
}) {
  const hex = '#' + color.rgb.toString(16).padStart(6, '0').toUpperCase();
  const isDisabled = !!color.disabled;
  return <div className="lholo-modal-backdrop">
    <div className="lholo-modal lholo-map-art-block-modal" role="dialog" aria-modal="true" aria-label={hex}>
      <div className="lholo-map-art-block-modal-header">
        <div className="lholo-map-art-block-modal-title">
          <MapArtColorSwatch rgb={color.rgb} shades={color.shades} stairMode={stairMode} />
          <div className="lholo-modal-title">{hex}</div>
        </div>
        <div className="lholo-map-art-block-modal-actions">
          <LHoloButton
            className="lholo-map-art-toggle-btn"
            label={labels[isDisabled ? 'mapArt.enableColor' : 'mapArt.disableColor']}
            disabled={disabled || (!isDisabled && !canDisable)}
            onClick={onToggleDisabled}
          />
          <LHoloCloseButton label={labels['button.close']} onClick={onClose} />
        </div>
      </div>
      <div className="lholo-map-art-block-modal-body">
        <NativeScrollView>
          <div className="lholo-map-art-block-options">
            {color.blocks.map(option => <NativeInteractive
              key={option.id}
              label={option.name}
              disabled={disabled}
              className={'lholo-map-art-block-option' + (option.id === color.block ? ' is-selected' : '')}
              onClick={() => onSelect(option.id)}
            >
              <LHoloItemIcon iconId={option.id} />
              <div className="lholo-map-art-block-option-name">{option.name}</div>
            </NativeInteractive>)}
          </div>
        </NativeScrollView>
      </div>
    </div>
  </div>;
}
