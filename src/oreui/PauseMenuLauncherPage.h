#pragma once

#include <string_view>

namespace lholo::oreui {

inline constexpr std::string_view kPauseMenuLauncherPage = R"(<!doctype html>
<html>
<head>
<meta charset="utf-8">
<link rel="stylesheet" href="/hbui/index-aa96eedc6c94fe36a35b.css">
<link rel="stylesheet" href="/hbui/menus-theme-ed1e9065b019d5f4427f.css">
<style>
html,body{width:100%;height:100%;margin:0;background:transparent;pointer-events:none}
#launcher{position:absolute}
/* The stock elevated state extends upward for inline menu rows. Keep it inside the draggable slot. */
#launcher-face{position:absolute;top:0;right:0;bottom:0;left:0;margin-top:0;box-sizing:border-box;
    border-style:solid;border-color:transparent;color:#1e1e1f;white-space:nowrap}
#launcher-face.aa774b05edc36b6b9cad{top:0.4rem}
#launcher-label{position:relative}
#button-textures{position:absolute;visibility:hidden}
</style>
</head>
<body class="menus">
<div id="launcher" style="display:none">
    <div id="launcher-face" role="button" class="ea177ddf9570a0b9e479 ebc4cea261e004d136e0 a07f74aeedffd32d6036">
        <div class="edd18a6c5d3a0b4b3fef">
            <div class="c11f18516a133c0590ea bd670b871808c3e54a54">
                <div id="launcher-label" class="e41d8159223d4eea19af">LHolo</div>
            </div>
        </div>
    </div>
</div>
<div id="button-textures"></div>
<script>
const engine = window.engine;
const launcher = document.getElementById('launcher');
const face = document.getElementById('launcher-face');
const label = document.getElementById('launcher-label');
// These are the installed 26.60.05 control stylesheet's state classes.
const hoveredClass = 'f6ba3f4896db233fd003';
const pressedClass = 'aa774b05edc36b6b9cad';
const baseClass = face.className;
let bounds;
let scaleReady = false;
let labelFrame;

function alignLabel() {
    if (labelFrame !== undefined || launcher.style.display === 'none') return;
    labelFrame = requestAnimationFrame(() => {
        labelFrame = undefined;
        label.style.left = '0px';
        label.style.top = '0px';
        const rect = label.getBoundingClientRect();
        label.style.left = (Math.round(rect.left) - rect.left) + 'px';
        label.style.top = (Math.round(rect.top) - rect.top) + 'px';
    });
}

function showWhenReady() {
    if (bounds && scaleReady && launcher.style.display === 'none') launcher.style.display = 'flex';
}

engine.on('lholo:pause-launcher', payload => {
    const {x, y, width, height, hover, pressed} = JSON.parse(payload);
    const moved = !bounds || bounds.x !== x || bounds.y !== y || bounds.width !== width || bounds.height !== height;
    if (moved) {
        launcher.style.left = x * 100 + '%';
        launcher.style.top = y * 100 + '%';
        launcher.style.width = width * 100 + '%';
        launcher.style.height = height * 100 + '%';
        bounds = {x, y, width, height};
    }
    const pressedChanged = face.classList.contains(pressedClass) !== pressed;
    const state = pressed ? pressedClass : hover ? hoveredClass : '';
    const classes = state ? baseClass + ' ' + state : baseClass;
    if (face.className !== classes) face.className = classes;
    showWhenReady();
    if (moved || pressedChanged) alignLabel();
});

const displayQuery = 'core.device.display';
let displayQueryId = 0;
for (const letter of displayQuery)
    displayQueryId = (displayQueryId * 31 + letter.charCodeAt(0)) >>> 0;

function applyDisplayScale(display) {
    const scale = display.guiScaleBase + display.guiScaleModifier + Number(display.guiAccessibilityScaling);
    // The vanilla Ore UI root uses 5 CSS pixels per GUI scale step.
    const fontSize = 5 * scale + 'px';
    if (document.documentElement.style.fontSize === fontSize && scaleReady) return;
    document.documentElement.style.fontSize = fontSize;
    scaleReady = true;
    showWhenReady();
    alignLabel();
}

engine.on('query:subscribed/' + displayQueryId, applyDisplayScale);
engine.on('query:updated/' + displayQueryId, applyDisplayScale);
requestAnimationFrame(() => engine.trigger('query:subscribe/' + displayQuery, displayQueryId));

// Gameface can load an image the first time a state becomes visible.
// Warm the installed 26.60.05 skin before the native view publishes the button.
const buttonTextures = document.getElementById('button-textures');
const skins = [
    'pressable_elevated_secondary_default-0aacffbfa726a8184fc5.png',
    'pressable_elevated_secondary_hovered-758970b376da9eb299da.png',
    'pressable_secondary_pressed-87bba1faba891ebfa7fc.png'
];
Promise.all(skins.map(file => new Promise(resolve => {
    const image = new Image();
    image.addEventListener('load', resolve);
    image.src = '/hbui/assets/' + file;
    buttonTextures.appendChild(image);
}))).then(() => requestAnimationFrame(() => {
    engine.trigger('core:telemetry:firstContentfulPaint');
    engine.trigger('core:telemetry:firstMeaningfulPaint');
}));
</script>
</body>
</html>)";

}
