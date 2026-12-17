import { Body, Card, Screen, Title } from '../components/ui';
import { t } from '../lib/i18n';

export default function Manual() {
  return (
    <Screen>
      <Title>{t.manual.title}</Title>
      {t.manual.steps.map(([label, text]) => (
        <Card key={label} label={label}>
          <Body>{text}</Body>
        </Card>
      ))}
    </Screen>
  );
}
