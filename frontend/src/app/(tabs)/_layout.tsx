import { NativeTabs } from 'expo-router/native-tabs';
import { t } from '../../lib/i18n';
import { colors } from '../../theme';

export default function TabLayout() {
  return (
    <NativeTabs
      backgroundColor={process.env.EXPO_OS === 'android' ? colors.background : undefined}
      indicatorColor={colors.glassActive}
      iconColor={{ default: colors.textSecondary, selected: colors.text }}
      labelStyle={{ default: { color: colors.textSecondary }, selected: { color: colors.text } }}
    >
      <NativeTabs.Trigger name="index">
        <NativeTabs.Trigger.Icon sf="house.fill" md="home" />
        <NativeTabs.Trigger.Label>{t.tabs.home}</NativeTabs.Trigger.Label>
      </NativeTabs.Trigger>
      <NativeTabs.Trigger name="group">
        <NativeTabs.Trigger.Icon sf="person.2.fill" md="group" />
        <NativeTabs.Trigger.Label>{t.tabs.group}</NativeTabs.Trigger.Label>
      </NativeTabs.Trigger>
      <NativeTabs.Trigger name="connect">
        <NativeTabs.Trigger.Icon sf="dot.radiowaves.left.and.right" md="bluetooth" />
        <NativeTabs.Trigger.Label>{t.tabs.connect}</NativeTabs.Trigger.Label>
      </NativeTabs.Trigger>
    </NativeTabs>
  );
}
