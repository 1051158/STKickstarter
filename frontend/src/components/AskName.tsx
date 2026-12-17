import { useState } from 'react';
import { t } from '../lib/i18n';
import { NAME_LEN, newProfile } from '../lib/profile';
import { useApp } from '../lib/state';
import { Button, Field, Screen, Title } from './ui';

export default function AskName() {
  const { setProfile } = useApp();
  const [name, setName] = useState('');
  const valid = name.trim() !== '';
  const submit = () => valid && setProfile(newProfile(name.trim()));

  return (
    <Screen centered>
      <Title subtitle={t.welcome.subtitle}>{t.welcome.title}</Title>
      <Field
        label={t.welcome.name}
        value={name}
        onChangeText={setName}
        onSubmitEditing={submit}
        maxLength={NAME_LEN}
        autoComplete="given-name"
      />
      <Button label={t.welcome.next} onPress={submit} disabled={!valid} />
    </Screen>
  );
}
