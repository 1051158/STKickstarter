import Ionicons from '@expo/vector-icons/Ionicons';
import { router } from 'expo-router';
import { Pressable, StyleSheet, View } from 'react-native';
import { Avatar, Hint, MenuRow, Screen, Title } from '../../components/ui';
import { t } from '../../lib/i18n';
import { useApp } from '../../lib/state';
import { colors, layout, size, space } from '../../theme';

export default function Home() {
  const { profile, board } = useApp();
  if (!profile) return null;
  return (
    <Screen>
      <Pressable accessibilityRole="button" accessibilityLabel={t.home.edit} onPress={() => router.push('/account')}>
        <Avatar big name={profile.displayName} color={profile.color} />
        <View style={styles.badge}>
          <Ionicons name="pencil" size={size.iconSmall} color={colors.text} />
        </View>
      </Pressable>
      <Title>{t.home.hi(profile.displayName)}</Title>
      {board?.lost ? <Hint>{t.lost.active}</Hint> : null}
      <View style={styles.menu}>
        <MenuRow icon="people" label={t.home.group} onPress={() => router.navigate('/group')} />
        <MenuRow icon="chatbubble" label={t.home.presets} onPress={() => router.push('/presets')} />
        <MenuRow icon="locate" label={t.home.lost} onPress={() => router.push('/lost')} />
        <MenuRow icon="book" label={t.home.manual} onPress={() => router.push('/manual')} />
      </View>
    </Screen>
  );
}

const styles = StyleSheet.create({
  badge: {
    position: 'absolute',
    right: 0,
    bottom: 0,
    width: size.avatarBadge,
    height: size.avatarBadge,
    borderRadius: size.avatarBadge / 2,
    backgroundColor: colors.badge,
    borderWidth: layout.borderWidth,
    borderColor: colors.glassBorder,
    alignItems: 'center',
    justifyContent: 'center',
  },
  menu: { alignSelf: 'stretch', alignItems: 'center', gap: space.m },
});
