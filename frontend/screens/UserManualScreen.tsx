import { Body, Button, Card, Title } from '../ui';

type Props = {
  onBack: () => void;
};

export default function UserManualScreen({ onBack }: Props) {
  return (
    <>
      <Title subtitle="How to set up and use your Buddy">User manual</Title>

      <Card label="1. Set up your profile">
        <Body>Tap your avatar on Home to change your name and color.</Body>
      </Card>

      <Card label="2. Join or create a group">
        <Body>Use the Group tab to create a group or join with a name and 6-digit PIN.</Body>
      </Card>

      <Card label="3. Customize preset messages">
        <Body>Add up to 8 short messages (26 chars max) in Preset messages.</Body>
      </Card>

      <Card label="4. Connect your device">
        <Body>Hold USER for 3 seconds, tap Scan for devices in Connect, and enter the 6-digit code.</Body>
      </Card>

      <Button label="Back" onPress={onBack} />
    </>
  );
}
