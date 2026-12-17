import { Stack } from 'expo-router';
import { StatusBar } from 'expo-status-bar';
import { t } from '../lib/i18n';
import { StateProvider, useApp } from '../lib/state';
import { colors } from '../theme';

export default function Layout() {
  return (
    <StateProvider>
      <StatusBar style="light" />
      <Screens />
    </StateProvider>
  );
}

function Screens() {
  const { profile } = useApp();
  return (
    <Stack
      screenOptions={{
        title: '',
        headerTransparent: true,
        headerTintColor: colors.text,
        headerBackTitle: t.back,
        contentStyle: { backgroundColor: colors.background },
      }}
    >
      <Stack.Protected guard={!profile}>
        <Stack.Screen name="welcome" options={{ headerShown: false }} />
      </Stack.Protected>
      <Stack.Protected guard={!!profile}>
        <Stack.Screen name="(tabs)" options={{ headerShown: false }} />
        <Stack.Screen name="account" />
        <Stack.Screen name="presets" />
        <Stack.Screen name="manual" />
        <Stack.Screen name="lost" />
      </Stack.Protected>
      <Stack.Screen name="join" />
    </Stack>
  );
}
