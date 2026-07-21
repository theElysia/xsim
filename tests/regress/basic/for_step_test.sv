module for_step_test;
    reg [7:0] val;
    initial begin
        val = 0;
        for (int i = 0; i < 4; ++i) begin
            val = i[7:0];
        end
        $finish;
    end
endmodule
