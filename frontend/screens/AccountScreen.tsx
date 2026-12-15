import { CSSProperties, PointerEvent as ReactPointerEvent, useRef, useState } from 'react';
import { colors, layout, radius, size, space } from '../theme';
import { Button, Field, Icon } from '../ui';

type Props = {
  displayName: string;
  avatarColor: string;
  onSave: (displayName: string, color: string) => void;
  onClose: () => void;
};

const WHEEL_SIZE = 216;
const WHEEL_RADIUS = WHEEL_SIZE / 2;

function hsvToHex(h: number, s: number, v = 1): string {
  const c = v * s;
  const x = c * (1 - Math.abs(((h / 60) % 2) - 1));
  const m = v - c;
  let r = 0;
  let g = 0;
  let b = 0;
  if (h < 60) [r, g, b] = [c, x, 0];
  else if (h < 120) [r, g, b] = [x, c, 0];
  else if (h < 180) [r, g, b] = [0, c, x];
  else if (h < 240) [r, g, b] = [0, x, c];
  else if (h < 300) [r, g, b] = [x, 0, c];
  else [r, g, b] = [c, 0, x];
  const toHex = (n: number) => Math.round((n + m) * 255).toString(16).padStart(2, '0');
  return `#${toHex(r)}${toHex(g)}${toHex(b)}`;
}

function hexToHs(hex: string): { h: number; s: number } {
  const clean = hex.replace('#', '');
  if (clean.length !== 6) return { h: 248, s: 0.53 };
  const r = parseInt(clean.slice(0, 2), 16) / 255;
  const g = parseInt(clean.slice(2, 4), 16) / 255;
  const b = parseInt(clean.slice(4, 6), 16) / 255;
  const max = Math.max(r, g, b);
  const min = Math.min(r, g, b);
  const d = max - min;
  const s = max === 0 ? 0 : d / max;
  let h = 0;
  if (d !== 0) {
    if (max === r) h = 60 * (((g - b) / d) % 6);
    else if (max === g) h = 60 * ((b - r) / d + 2);
    else h = 60 * ((r - g) / d + 4);
  }
  if (h < 0) h += 360;
  return { h, s };
}

export default function AccountScreen({ displayName, avatarColor, onSave, onClose }: Props) {
  const initial = hexToHs(avatarColor);
  const [name, setName] = useState(displayName);
  const [hue, setHue] = useState(initial.h);
  const [sat, setSat] = useState(initial.s);
  const wheelRef = useRef<HTMLDivElement | null>(null);
  const dragging = useRef(false);

  const selectedHex = hsvToHex(hue, sat, 1);
  const valid = name.trim() !== '';

  function pickFromPoint(clientX: number, clientY: number) {
    const el = wheelRef.current;
    if (!el) return;
    const rect = el.getBoundingClientRect();
    const cx = rect.left + rect.width / 2;
    const cy = rect.top + rect.height / 2;
    const dx = clientX - cx;
    const dy = clientY - cy;
    const dist = Math.min(Math.hypot(dx, dy), rect.width / 2);
    const angle = ((Math.atan2(dy, dx) * 180) / Math.PI + 360) % 360;
    setHue(angle);
    setSat(dist / (rect.width / 2));
  }

  function onPointerDown(e: ReactPointerEvent<HTMLDivElement>) {
    dragging.current = true;
    e.currentTarget.setPointerCapture(e.pointerId);
    pickFromPoint(e.clientX, e.clientY);
  }

  function onPointerMove(e: ReactPointerEvent<HTMLDivElement>) {
    if (!dragging.current) return;
    pickFromPoint(e.clientX, e.clientY);
  }

  function onPointerUp(e: ReactPointerEvent<HTMLDivElement>) {
    dragging.current = false;
    if (e.currentTarget.hasPointerCapture(e.pointerId)) {
      e.currentTarget.releasePointerCapture(e.pointerId);
    }
  }

  function submit() {
    if (!valid) return;
    onSave(name.trim(), selectedHex);
  }

  const rad = (hue * Math.PI) / 180;
  const indicatorX = WHEEL_RADIUS + Math.cos(rad) * sat * (WHEEL_RADIUS - 12);
  const indicatorY = WHEEL_RADIUS + Math.sin(rad) * sat * (WHEEL_RADIUS - 12);

  return (
    <div style={cardStyle}>
      <button type="button" className="stk-btn" aria-label="Close account" onClick={onClose} style={closeButtonStyle}>
        <Icon name="close" size={16} color={colors.text} />
      </button>

      <div
        ref={wheelRef}
        role="slider"
        aria-label="Profile color"
        aria-valuetext={selectedHex}
        tabIndex={0}
        onPointerDown={onPointerDown}
        onPointerMove={onPointerMove}
        onPointerUp={onPointerUp}
        onPointerCancel={onPointerUp}
        style={wheelStyle}
      >
        <div style={wheelSaturationOverlayStyle} />
        <div
          style={{
            ...indicatorStyle,
            left: indicatorX,
            top: indicatorY,
            backgroundColor: selectedHex,
          }}
        />
      </div>

      <Field
        label="Username"
        value={name}
        onChangeText={setName}
        onSubmitEditing={submit}
        maxLength={30}
      />

      <Button label="Save changes" onPress={submit} disabled={!valid} />
    </div>
  );
}

const cardStyle: CSSProperties = {
  position: 'relative',
  width: size.input,
  maxWidth: '100%',
  backgroundColor: 'rgba(251, 252, 253, 0.1)',
  border: `${layout.borderWidth}px solid ${colors.glassBorder}`,
  borderRadius: radius.pill,
  padding: '44px 20px 28px',
  display: 'flex',
  flexDirection: 'column',
  alignItems: 'center',
  gap: 24,
  boxSizing: 'border-box',
};

const closeButtonStyle: CSSProperties = {
  position: 'absolute',
  top: 16,
  right: 16,
  width: 36,
  height: 36,
  borderRadius: 18,
  backgroundColor: colors.glass,
  border: `${layout.borderWidth}px solid ${colors.glassBorder}`,
  display: 'flex',
  alignItems: 'center',
  justifyContent: 'center',
  boxSizing: 'border-box',
};

const wheelStyle: CSSProperties = {
  position: 'relative',
  width: WHEEL_SIZE,
  height: WHEEL_SIZE,
  borderRadius: WHEEL_RADIUS,
  backgroundImage:
    'conic-gradient(from 90deg, #FF0000 0deg, #FFFF00 60deg, #00FF00 120deg, #00FFFF 180deg, #0000FF 240deg, #FF00FF 300deg, #FF0000 360deg)',
  cursor: 'crosshair',
  touchAction: 'none',
  userSelect: 'none',
  boxSizing: 'border-box',
  marginBottom: space.xs,
};

const wheelSaturationOverlayStyle: CSSProperties = {
  position: 'absolute',
  inset: 0,
  borderRadius: WHEEL_RADIUS,
  backgroundImage: 'radial-gradient(circle, rgba(255, 255, 255, 1) 0%, rgba(255, 255, 255, 0) 100%)',
  pointerEvents: 'none',
};

const indicatorStyle: CSSProperties = {
  position: 'absolute',
  width: 24,
  height: 24,
  borderRadius: 12,
  border: '2px solid rgba(255, 255, 255, 0.9)',
  boxShadow: '0 2px 8px rgba(0, 0, 0, 0.35)',
  transform: 'translate(-50%, -50%)',
  pointerEvents: 'none',
  boxSizing: 'border-box',
};
