package com.example.robotwificontroller;

import androidx.appcompat.app.AppCompatActivity;

import android.os.AsyncTask;
import android.os.Bundle;
import android.view.MotionEvent;
import android.widget.EditText;
import android.widget.ImageButton;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;
import android.os.Handler;

import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

public class MainActivity extends AppCompatActivity {

    EditText etIp;
    SeekBar seekBar;
    TextView tvSpeedValue, tvStatus;

    int speed = 0;

    Handler handler = new Handler();
    Runnable repeatRunnable;
    boolean isRepeating = false;
    String activeCommand = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);

        etIp = findViewById(R.id.etIp);
        seekBar = findViewById(R.id.seekBarSpeed);
        tvSpeedValue = findViewById(R.id.tvSpeedValue);
        tvStatus = findViewById(R.id.tvStatus);

        // BUTTONS
        setupButton(R.id.btnUp, "F");
        setupButton(R.id.btnDown, "B");
        setupButton(R.id.btnLeft, "L");
        setupButton(R.id.btnRight, "R");
        setupButton(R.id.btnUpRight, "I");
        setupButton(R.id.btnUpLeft, "G");
        setupButton(R.id.btnDownRight, "J");
        setupButton(R.id.btnDownLeft, "H");

        // SEEK BAR
        seekBar.setMax(255);
        seekBar.setProgress(0);
        tvSpeedValue.setText("0");

        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                speed = progress;
                tvSpeedValue.setText(String.valueOf(progress));
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override public void onStopTrackingTouch(SeekBar seekBar) {}
        });
    }

    private void setupButton(int id, String cmd) {
        ImageButton btn = findViewById(id);

        btn.setOnTouchListener((v, event) -> {
            switch (event.getAction()) {

                case MotionEvent.ACTION_DOWN:
                    activeCommand = cmd;
                    sendCommand(cmd);
                    startRepeat();
                    break;

                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    stopRepeat();
                    sendCommand("S"); // STOP
                    break;
            }
            return true;
        });
    }

    private void startRepeat() {
        if (isRepeating) return;
        isRepeating = true;

        repeatRunnable = new Runnable() {
            @Override
            public void run() {
                sendCommand(activeCommand);
                handler.postDelayed(this, 150);
            }
        };
        handler.post(repeatRunnable);
    }

    private void stopRepeat() {
        isRepeating = false;
        handler.removeCallbacks(repeatRunnable);
    }

    private void sendCommand(String cmd) {
        String ip = etIp.getText().toString().trim();
        if (ip.isEmpty()) {
            Toast.makeText(this, "Masukkan IP NodeMCU", Toast.LENGTH_SHORT).show();
            return;
        }

        String url = "http://" + ip + "/command?dir=" + cmd + "&spd=" + speed;

        new HttpGet().execute(url);
        tvStatus.setText("Send: " + cmd + " | speed=" + speed);
    }

    private class HttpGet extends AsyncTask<String, Void, String> {
        @Override
        protected String doInBackground(String... urls) {
            try {
                URL u = new URL(urls[0]);
                HttpURLConnection c = (HttpURLConnection) u.openConnection();
                c.setRequestMethod("GET");
                c.setConnectTimeout(1500);
                c.setReadTimeout(1500);

                InputStream is = c.getInputStream();
                is.close();

                return "OK " + c.getResponseCode();
            } catch (Exception e) {
                return "ERR: " + e.getMessage();
            }
        }

        @Override
        protected void onPostExecute(String s) {
            tvStatus.setText(s);
        }
    }
}
