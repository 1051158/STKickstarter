import { DarkTheme, Stack, ThemeProvider } from 'expo-router';
import { StatusBar } from 'expo-status-bar';
import AskName from '../components/AskName';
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
  if (!profile) return <AskName />; // an invite link opens its screen after this
  return (
    <ThemeProvider value={DarkTheme}>
      <Stack
        screenOptions={{
          title: '',
          headerTransparent: true,
          headerBackTitle: t.back,
          contentStyle: { backgroundColor: colors.background },
        }}
      >
        <Stack.Screen name="(tabs)" options={{ headerShown: false }} />
      </Stack>
    </ThemeProvider>
  );
}
