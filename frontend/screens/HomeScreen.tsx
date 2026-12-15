import { CSSProperties } from 'react';
import { hexToRgba } from '../lib/profile';
import { colors, font, layout, size, space } from '../theme';
import { Icon, MenuRow } from '../ui';

type Props = {
  displayName: string;
  avatarColor: string;
  onOpenAccount: () => void;
  onOpenGroups: () => void;
  onOpenPresets: () => void;
  onOpenManual: () => void;
};

export default function HomeScreen({
  displayName,
  avatarColor,
  onOpenAccount,
  onOpenGroups,
  onOpenPresets,
  onOpenManual,
}: Props) {
  const initial = displayName.trim().charAt(0).toUpperCase() || '?';

  return (
    <>
      <div style={headerStyle}>
        <button
          type="button"
          className="stk-btn"
          aria-label="Edit account"
          onClick={onOpenAccount}
          style={avatarButtonStyle}
        >
          <div
            style={{
              ...avatarCircleStyle,
              backgroundColor: hexToRgba(avatarColor, 0.28),
              borderColor: hexToRgba(avatarColor, 0.65),
            }}
          >
            <span style={avatarInitialStyle}>{initial}</span>
          </div>
          <span style={editBadgeStyle} aria-hidden="true">
            <Icon name="pencil" size={16} color={colors.text} />
          </span>
        </button>
        <div style={greetingStyle}>Hi, {displayName}</div>
      </div>

      <div style={menuListStyle}>
        <MenuRow icon="people" label="Groups" onPress={onOpenGroups} />
        <MenuRow icon="chatbubble" label="Preset messages" onPress={onOpenPresets} />
        <MenuRow icon="book" label="User manual" onPress={onOpenManual} />
      </div>
    </>
  );
}

const headerStyle: CSSProperties = {
  display: 'flex',
  flexDirection: 'column',
  alignItems: 'center',
  gap: 20,
  marginTop: space.m,
};

const avatarButtonStyle: CSSProperties = {
  position: 'relative',
  width: size.avatar,
  height: size.avatar,
  border: 'none',
  borderRadius: size.avatar / 2,
  display: 'flex',
  alignItems: 'center',
  justifyContent: 'center',
};

const avatarCircleStyle: CSSProperties = {
  width: size.avatar,
  height: size.avatar,
  borderRadius: size.avatar / 2,
  border: `${layout.borderWidth}px solid ${colors.glassBorder}`,
  display: 'flex',
  alignItems: 'center',
  justifyContent: 'center',
  boxSizing: 'border-box',
};

const avatarInitialStyle: CSSProperties = {
  ...font.title,
  fontSize: 44,
  lineHeight: '50px',
  color: colors.text,
};

const editBadgeStyle: CSSProperties = {
  position: 'absolute',
  right: 2,
  bottom: 2,
  width: size.avatarBadge,
  height: size.avatarBadge,
  borderRadius: size.avatarBadge / 2,
  backgroundColor: 'rgba(20, 18, 80, 0.85)',
  border: `${layout.borderWidth}px solid ${colors.glassBorder}`,
  display: 'flex',
  alignItems: 'center',
  justifyContent: 'center',
  boxSizing: 'border-box',
};

const greetingStyle: CSSProperties = {
  ...font.title,
  color: colors.text,
  textAlign: 'center',
};

const menuListStyle: CSSProperties = {
  width: '100%',
  display: 'flex',
  flexDirection: 'column',
  alignItems: 'center',
  gap: space.m,
};
